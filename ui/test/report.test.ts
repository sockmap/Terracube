import { expect, test } from "vitest";
import { buildTree, pathTo, readReport, type TreeNode } from "../src/data";
import { formatBytes, formatChange, formatDate, formatShare } from "../src/format";
import { layoutTree, neighbour, squarify } from "../src/layout";

const columns = {
  totalEntries: 6,
  names: ["", "big", "small", "movie"],
  parents: [0, 0, 0, 1],
  kinds: [1, 1, 0, 0],
  flags: [0, 0, 0, 0],
  disk: [1000, 900, 60, 800],
  logical: [1000, 900, 60, 800],
  files: [5, 3, 1, 1],
  ages: [6, 6, 0, 2],
  modified: [0, 0, 5, 5],
  groups: [8, 8, 0, 0],
  remainders: [[0, 1, 40, 40], [1, 2, 100, 100]] as [number, number, number, number][],
};

test("the tree is rebuilt with grouped remainders, largest first", () => {
  const root = buildTree(columns);
  expect(root.children.map((node) => node.name)).toEqual(["big", "small", "1 smaller items"]);
  const sum = (node: TreeNode) => node.children.reduce((total, child) => total + child.disk, 0);
  expect(sum(root)).toBe(root.disk);
  expect(pathTo(root.children[0]!.children[0]!).map((node) => node.name)).toEqual(["", "big", "movie"]);
});

test("damaged data is refused", () => {
  expect(readReport("null")).toBeNull();
  expect(() => readReport("{")).toThrow();
  expect(() => readReport('{"schema":"other"}')).toThrow();
  expect(() => buildTree({ ...columns, disk: [1] })).toThrow();
  expect(() => buildTree({ ...columns, parents: [0, 3, 0, 1] })).toThrow();
  expect(() => buildTree({ ...columns, names: [] })).toThrow();
});

test("boxes keep their proportions and stay inside without overlap", () => {
  const sizes = [500, 300, 90, 60, 30, 15, 5, 0];
  const boxes = squarify(sizes, { x: 0, y: 0, width: 400, height: 250 });
  expect(boxes).toHaveLength(7);
  boxes.forEach((box, index) => {
    expect(box.width * box.height).toBeCloseTo((sizes[index]! / 1000) * 100_000, 3);
    expect(box.x + box.width).toBeLessThanOrEqual(400.001);
    expect(box.y + box.height).toBeLessThanOrEqual(250.001);
    for (const other of boxes.slice(index + 1)) {
      const width = Math.min(box.x + box.width, other.x + other.width) - Math.max(box.x, other.x);
      const height = Math.min(box.y + box.height, other.y + other.height) - Math.max(box.y, other.y);
      expect(Math.min(width, height)).toBeLessThan(0.001);
    }
  });
  expect(squarify([0, 0], { x: 0, y: 0, width: 10, height: 10 })).toEqual([]);
});

test("arrow keys reach a neighbouring cell", () => {
  const cells = layoutTree(buildTree(columns), 800, 400);
  const small = cells.find((cell) => cell.node.name === "small")!;
  expect(neighbour(cells, small, "ArrowLeft")).toBeDefined();
  expect(neighbour(cells, small, "ArrowLeft")!.x).toBeLessThan(small.x);
});

test("numbers are written like the command line writes them", () => {
  expect(formatBytes(1023)).toBe("1023 B");
  expect(formatBytes(1024 * 1024 - 1)).toBe("1.0 MiB");
  expect(formatChange(-2048)).toBe("\u22122.0 KiB");
  expect(formatChange(2048)).toBe("+2.0 KiB");
  expect(formatShare(1, 0)).toBe("0.0%");
  expect(formatDate(0)).toBe("unknown");
  expect(formatDate(1e15)).toBe("unknown");
});
