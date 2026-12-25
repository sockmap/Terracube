import type { TreeNode } from "./data";

export interface Box {
  x: number;
  y: number;
  width: number;
  height: number;
}
export interface Cell extends Box {
  node: TreeNode;
  depth: number;
  open: boolean;
}

const gap = 2;
const headerHeight = 22;
const deepest = 3;
const smallestSide = 5;

function worstRatio(areas: number[], side: number): number {
  const total = areas.reduce((sum, area) => sum + area, 0);
  const thickness = total / side;
  return Math.max(...areas.map((area) => Math.max(thickness ** 2 / area, area / thickness ** 2)));
}

export function squarify(sizes: number[], box: Box): Box[] {
  const total = sizes.reduce((sum, size) => sum + size, 0);
  const scale = total > 0 ? (box.width * box.height) / total : 0;
  const boxes: Box[] = [];
  let { x, y, width, height } = box;
  let start = 0;
  while (start < sizes.length && (sizes[start] ?? 0) * scale > 0) {
    const side = Math.max(Math.min(width, height), 1e-6);
    const row = [(sizes[start] ?? 0) * scale];
    let next = start + 1;
    while (next < sizes.length) {
      const area = (sizes[next] ?? 0) * scale;
      if (area <= 0 || worstRatio([...row, area], side) > worstRatio(row, side)) {
        break;
      }
      row.push(area);
      next += 1;
    }
    const thickness = row.reduce((sum, area) => sum + area, 0) / side;
    let offset = 0;
    for (const area of row) {
      const length = area / thickness;
      boxes.push(
        width >= height
          ? { x, y: y + offset, width: thickness, height: length }
          : { x: x + offset, y, width: length, height: thickness },
      );
      offset += length;
    }
    if (width >= height) {
      x += thickness;
      width -= thickness;
    } else {
      y += thickness;
      height -= thickness;
    }
    start = next;
  }
  return boxes;
}

export function layoutTree(folder: TreeNode, width: number, height: number): Cell[] {
  const cells: Cell[] = [];
  const place = (parent: TreeNode, box: Box, depth: number) => {
    const boxes = squarify(parent.children.map((child) => child.disk), box);
    boxes.forEach((slot, index) => {
      const node = parent.children[index];
      const inner = { x: slot.x, y: slot.y, width: slot.width - gap, height: slot.height - gap };
      if (!node || inner.width < smallestSide || inner.height < smallestSide) {
        return;
      }
      const open = node.children.length > 0 && depth < deepest && inner.width > 70 && inner.height > 60;
      cells.push({ ...inner, node, depth, open });
      if (open) {
        const content = {
          x: inner.x + 4,
          y: inner.y + headerHeight,
          width: inner.width - 6,
          height: inner.height - headerHeight - 2,
        };
        place(node, content, depth + 1);
      }
    });
  };
  place(folder, { x: 0, y: 0, width, height }, 1);
  return cells;
}

export function neighbour(cells: Cell[], from: Cell, key: string): Cell | undefined {
  const centre = (cell: Cell) => ({ x: cell.x + cell.width / 2, y: cell.y + (cell.open ? 10 : cell.height / 2) });
  const origin = centre(from);
  const horizontal = key === "ArrowLeft" || key === "ArrowRight";
  const sign = key === "ArrowRight" || key === "ArrowDown" ? 1 : -1;
  let best: Cell | undefined;
  let bestScore = Infinity;
  for (const cell of cells) {
    const point = centre(cell);
    const along = (horizontal ? point.x - origin.x : point.y - origin.y) * sign;
    const across = Math.abs(horizontal ? point.y - origin.y : point.x - origin.x);
    if (cell !== from && along > 1 && along + across * 2 < bestScore) {
      best = cell;
      bestScore = along + across * 2;
    }
  }
  return best;
}
