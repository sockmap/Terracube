import { useEffect, useMemo, useRef, useState, type KeyboardEvent } from "react";
import { fillOf, textOn } from "./colours";
import type { TreeNode } from "./data";
import { formatBytes, formatCount, formatDate, formatShare } from "./format";
import { layoutTree, neighbour, type Cell } from "./layout";

interface Props {
  folder: TreeNode;
  group: number | null;
  onOpen: (node: TreeNode) => void;
}

function describe(node: TreeNode): string {
  if (node.kind === "folder") {
    return `${formatCount(node.files)} files`;
  }
  return node.kind === "file" ? `changed ${formatDate(node.modified)}` : "";
}

export function Treemap({ folder, group, onOpen }: Props) {
  const frame = useRef<HTMLDivElement>(null);
  const [size, setSize] = useState({ width: 0, height: 0 });
  const [active, setActive] = useState<Cell | null>(null);
  const [focused, setFocused] = useState(0);

  useEffect(() => {
    const element = frame.current;
    if (!element) {
      return;
    }
    const observer = new ResizeObserver(() => setSize({ width: element.clientWidth, height: element.clientHeight }));
    observer.observe(element);
    return () => observer.disconnect();
  }, []);

  const cells = useMemo(() => layoutTree(folder, size.width, size.height), [folder, size]);

  useEffect(() => {
    setActive(null);
    setFocused(0);
  }, [folder]);

  const press = (event: KeyboardEvent, cell: Cell) => {
    if (event.key === "Escape" || event.key === "Backspace") {
      if (folder.parent) {
        onOpen(folder.parent);
      }
    } else if (event.key.startsWith("Arrow")) {
      event.preventDefault();
      const next = neighbour(cells, cell, event.key);
      if (next) {
        frame.current?.querySelector<HTMLElement>(`[data-node="${next.node.id}"]`)?.focus();
      }
    }
  };

  const tip = active && {
    left: Math.max(0, Math.min(active.x + 8, size.width - 268)),
    top: active.y + active.height / 2 > size.height / 2 ? Math.max(0, active.y - 78) : active.y + 28,
  };

  return (
    <div
      ref={frame}
      role="group"
      aria-label={`Treemap of ${folder.name || "the scanned folder"}`}
      className="relative h-[62vh] min-h-96 w-full overflow-hidden bg-dune"
      onPointerLeave={() => setActive(null)}
    >
      {size.width > 0 && cells.length === 0 && <p className="p-6 text-lg">Nothing in this folder takes up space.</p>}
      {cells.map((cell, index) => {
        const { node } = cell;
        const fill = cell.open ? "#d6bf91" : fillOf(node, group);
        const labelled = cell.width > 58 && cell.height > 20;
        return (
          <button
            key={node.id}
            type="button"
            data-node={node.id}
            tabIndex={index === focused ? 0 : -1}
            aria-label={`${node.name}, ${formatBytes(node.disk)}, ${node.kind === "rest" ? "grouped" : node.kind}`}
            className="cell absolute overflow-hidden text-left"
            style={{ left: cell.x, top: cell.y, width: cell.width, height: cell.height, background: fill, color: textOn(cell.open ? "#b9aa8c" : fill) }}
            onPointerEnter={() => setActive(cell)}
            onFocus={() => {
              setActive(cell);
              setFocused(index);
            }}
            onBlur={() => setActive(null)}
            onKeyDown={(event) => press(event, cell)}
            onClick={() => node.kind === "folder" && node.children.length > 0 && onOpen(node)}
          >
            {labelled && (
              <span className="absolute inset-x-1.5 top-1 truncate text-[13px] leading-4 font-bold">
                {node.name}
                {(cell.open || cell.height < 40) && cell.width > 170 && (
                  <span className="ml-2 font-medium">{formatBytes(node.disk)}</span>
                )}
              </span>
            )}
            {labelled && !cell.open && cell.height >= 40 && (
              <span className="absolute inset-x-1.5 top-5 truncate text-xs">{formatBytes(node.disk)}</span>
            )}
          </button>
        );
      })}
      {active && tip && (
        <div className="pointer-events-none absolute z-10 w-64 bg-ink p-2.5 text-[#fff8e8]" style={tip}>
          <p className="text-lg leading-5 font-extrabold">
            {formatBytes(active.node.disk)}{" "}
            <span className="text-sm font-medium">{formatShare(active.node.disk, folder.disk)} of this view</span>
          </p>
          <p className="line-clamp-2 text-sm break-all">{active.node.name}</p>
          <p className="text-xs">{describe(active.node)}</p>
        </div>
      )}
    </div>
  );
}
