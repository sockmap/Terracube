export type EntryKind = "file" | "folder" | "link" | "rest";

export interface TreeNode {
  id: number;
  name: string;
  kind: EntryKind;
  disk: number;
  logical: number;
  files: number;
  age: number;
  modified: number;
  group: number;
  repeatedLink: boolean;
  parent: TreeNode | null;
  children: TreeNode[];
}

interface List<Item> {
  total: number;
  items: Item[];
}
interface Tally {
  files: number;
  diskSize: number;
  logicalSize: number;
}
export interface Change {
  path: string;
  state: "changed" | "added" | "removed";
  diskDelta: number;
  diskBefore: number;
  diskAfter: number;
}
export interface Issue {
  path: string;
  label: string;
  reason: string;
}
interface TreeColumns {
  totalEntries: number;
  names: string[];
  parents: number[];
  kinds: number[];
  flags: number[];
  disk: number[];
  logical: number[];
  files: number[];
  ages: number[];
  modified: number[];
  groups: number[];
  remainders: [number, number, number, number][];
}
export interface ReportData {
  schema: string;
  summary: {
    root: string;
    scannedAt: string;
    diskSize: number;
    logicalSize: number;
    files: number;
    folders: number;
    links: number;
    hardLinkRepeats: number;
    cloudOnlyFiles: number;
    issues: number;
  };
  tree: TreeColumns;
  largest: List<{ path: string; diskSize: number; logicalSize: number; modified: number }>;
  types: { groups: (Tally & { key: string; label: string })[]; extensions: List<Tally & { extension: string }> };
  ages: (Tally & { key: string; label: string })[];
  issues: List<Issue>;
  duplicates?: {
    reclaimable: number;
    minimumSize: number;
    groups: List<{ sha256: string; fileSize: number; reclaimable: number; paths: string[] }>;
    issues: List<Issue>;
  };
  comparison?: {
    rootBefore: string;
    differentRoots: boolean;
    scannedBefore: string;
    scannedAfter: string;
    diskDelta: number;
    folders: List<Change>;
    files: List<Change>;
  };
}

const kinds: EntryKind[] = ["file", "folder", "link"];
const hardLinkRepeat = 1;

export function readReport(text: string): ReportData | null {
  const data = JSON.parse(text) as ReportData | null;
  if (data === null) {
    return null;
  }
  if (data.schema !== "terracube/report/1") {
    throw new Error("The scan data has an unknown format");
  }
  return data;
}

export function buildTree(columns: TreeColumns): TreeNode {
  const nodes: TreeNode[] = [];
  const at = (column: number[], index: number) => {
    const value = column[index];
    if (typeof value !== "number") {
      throw new Error("The scan data is incomplete");
    }
    return value;
  };
  columns.names.forEach((name, id) => {
    const parent = id === 0 ? null : nodes[at(columns.parents, id)];
    if (parent === undefined) {
      throw new Error("The scan data has a broken folder structure");
    }
    const node: TreeNode = {
      id,
      name,
      kind: kinds[at(columns.kinds, id)] ?? "file",
      disk: at(columns.disk, id),
      logical: at(columns.logical, id),
      files: at(columns.files, id),
      age: at(columns.ages, id),
      modified: at(columns.modified, id),
      group: at(columns.groups, id),
      repeatedLink: (at(columns.flags, id) & hardLinkRepeat) !== 0,
      parent,
      children: [],
    };
    parent?.children.push(node);
    nodes.push(node);
  });
  const root = nodes[0];
  if (!root) {
    throw new Error("The scan data has no folder");
  }
  columns.remainders.forEach(([owner, count, disk, logical], position) => {
    const parent = nodes[owner];
    parent?.children.push({
      id: nodes.length + position,
      name: `${count.toLocaleString("en")} smaller items`,
      kind: "rest",
      disk,
      logical,
      files: count,
      age: -1,
      modified: 0,
      group: -1,
      repeatedLink: false,
      parent,
      children: [],
    });
  });
  for (const node of nodes) {
    node.children.sort((left, right) => right.disk - left.disk || left.id - right.id);
  }
  return root;
}

export function pathTo(node: TreeNode): TreeNode[] {
  const chain: TreeNode[] = [];
  for (let current: TreeNode | null = node; current; current = current.parent) {
    chain.unshift(current);
  }
  return chain;
}
