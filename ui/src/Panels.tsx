import type { ReactNode } from "react";
import { ageColours } from "./colours";
import type { Change, Issue, ReportData, TreeNode } from "./data";
import { formatBytes, formatChange, formatCount, formatDate, formatShare } from "./format";

function Table({ headings, rows }: { headings: string[]; rows: ReactNode[][] }) {
  return (
    <div className="overflow-x-auto">
      <table className="w-full border-collapse text-sm">
        <thead>
          <tr className="border-b-2 border-ink text-left">
            {headings.map((heading, index) => (
              <th key={heading} className={`py-1.5 pr-4 font-bold ${index > 0 ? "text-right whitespace-nowrap" : ""}`}>
                {heading}
              </th>
            ))}
          </tr>
        </thead>
        <tbody>
          {rows.map((cells, row) => (
            <tr key={row} className="border-b border-line">
              {cells.map((cell, index) => (
                <td
                  key={headings[index]}
                  className={`py-1.5 pr-4 ${index > 0 ? "text-right whitespace-nowrap tabular-nums" : "min-w-52 break-all"}`}
                >
                  {cell}
                </td>
              ))}
            </tr>
          ))}
        </tbody>
      </table>
    </div>
  );
}

function Shown({ total, shown }: { total: number; shown: number }) {
  return total > shown ? (
    <p className="mt-3 text-sm text-soil">
      The first {formatCount(shown)} of {formatCount(total)}.
    </p>
  ) : null;
}

function Bars({ rows, total }: { rows: { label: string; disk: number; files: number; colour: string }[]; total: number }) {
  const largest = Math.max(1, ...rows.map((row) => row.disk));
  return (
    <ul className="grid gap-3">
      {rows.map((row) => (
        <li key={row.label} className="grid gap-x-4 sm:grid-cols-[12rem_1fr] sm:items-center">
          <span className="font-bold">{row.label}</span>
          <span className="flex items-center gap-2 text-sm">
            <span
              className="h-5 shrink-0 rounded-r"
              style={{ width: `${(row.disk / largest) * 45}%`, background: row.colour }}
            />
            <span className="tabular-nums">
              {formatBytes(row.disk)}, {formatShare(row.disk, total)}, {formatCount(row.files)} files
            </span>
          </span>
        </li>
      ))}
    </ul>
  );
}

export function Contents({ folder, onOpen }: { folder: TreeNode; onOpen: (node: TreeNode) => void }) {
  if (folder.children.length === 0) {
    return <p>This folder is empty.</p>;
  }
  const shown = folder.children.slice(0, 200);
  return (
    <>
      <Table
        headings={["Name", "On disk", "Share", "File size", "Files"]}
        rows={shown.map((node) => [
          node.kind === "folder" && node.children.length > 0 ? (
            <button type="button" className="text-left font-bold text-clay underline" onClick={() => onOpen(node)}>
              {node.name}
            </button>
          ) : (
            <>
              {node.name}
              {node.kind === "link" && <span className="text-soil"> (link, not followed)</span>}
              {node.repeatedLink && <span className="text-soil"> (hard link, counted once elsewhere)</span>}
            </>
          ),
          formatBytes(node.disk),
          formatShare(node.disk, folder.disk),
          formatBytes(node.logical),
          formatCount(node.files),
        ])}
      />
      <Shown total={folder.children.length} shown={shown.length} />
    </>
  );
}

export function Largest({ data }: { data: ReportData }) {
  if (data.largest.items.length === 0) {
    return <p>There are no files in this scan.</p>;
  }
  return (
    <Table
      headings={["File", "On disk", "File size", "Changed"]}
      rows={data.largest.items.map((file) => [
        file.path,
        formatBytes(file.diskSize),
        formatBytes(file.logicalSize),
        formatDate(file.modified),
      ])}
    />
  );
}

export function Types({ data }: { data: ReportData }) {
  const groups = data.types.groups.filter((group) => group.files > 0).sort((a, b) => b.diskSize - a.diskSize);
  const { items, total } = data.types.extensions;
  return (
    <div className="grid grid-cols-1 gap-8">
      <Bars
        total={data.summary.diskSize}
        rows={groups.map((group) => ({
          label: group.label,
          disk: group.diskSize,
          files: group.files,
          colour: "var(--color-clay)",
        }))}
      />
      <Table
        headings={["Extension", "On disk", "File size", "Files"]}
        rows={items.map((row) => [
          row.extension ? `.${row.extension}` : "none",
          formatBytes(row.diskSize),
          formatBytes(row.logicalSize),
          formatCount(row.files),
        ])}
      />
      <Shown total={total} shown={items.length} />
    </div>
  );
}

export function Ages({ data }: { data: ReportData }) {
  return (
    <Bars
      total={data.summary.diskSize}
      rows={data.ages.map((band, index) => ({
        label: band.label,
        disk: band.diskSize,
        files: band.files,
        colour: ageColours[index] ?? "var(--color-fog)",
      }))}
    />
  );
}

export function Issues({ total, items }: { total: number; items: Issue[] }) {
  if (total === 0) {
    return <p>Every folder was read.</p>;
  }
  return (
    <>
      <Table
        headings={["Place", "Reason"]}
        rows={items.map((issue) => [issue.path, issue.reason ? `${issue.label}: ${issue.reason}` : issue.label])}
      />
      <Shown total={total} shown={items.length} />
    </>
  );
}

export function Duplicates({ duplicates }: { duplicates: NonNullable<ReportData["duplicates"]> }) {
  const { groups } = duplicates;
  if (groups.total === 0) {
    return <p>No identical files of {formatBytes(duplicates.minimumSize)} or more.</p>;
  }
  return (
    <div className="grid grid-cols-1 gap-5">
      <p className="text-lg">
        {formatBytes(duplicates.reclaimable)} sits in extra copies, in {formatCount(groups.total)} sets of identical files.
      </p>
      {groups.items.map((group) => (
        <section key={group.sha256} className="border-l-4 border-clay pl-3">
          <h3 className="font-bold">
            {group.paths.length} copies of {formatBytes(group.fileSize)}, {formatBytes(group.reclaimable)} extra
          </h3>
          <ul className="text-sm break-all">
            {group.paths.map((path) => (
              <li key={path}>{path}</li>
            ))}
          </ul>
        </section>
      ))}
      <Shown total={groups.total} shown={groups.items.length} />
      {duplicates.issues.total > 0 && <Issues {...duplicates.issues} />}
    </div>
  );
}

function Changes({ title, changes, total }: { title: string; changes: Change[]; total: number }) {
  const largest = Math.max(1, ...changes.map((change) => Math.abs(change.diskDelta)));
  return (
    <section>
      <Table
        headings={[title, "Change", "Before", "After"]}
        rows={changes.map((change) => [
          <>
            {change.path}
            {change.state !== "changed" && <span className="text-soil"> ({change.state})</span>}
            <span
              className="mt-1 block h-2"
              style={{
                width: `${Math.max(0.5, (Math.abs(change.diskDelta) / largest) * 100)}%`,
                background: change.diskDelta >= 0 ? "var(--color-clay)" : "var(--color-river)",
              }}
            />
          </>,
          formatChange(change.diskDelta),
          formatBytes(change.diskBefore),
          formatBytes(change.diskAfter),
        ])}
      />
      <Shown total={total} shown={changes.length} />
    </section>
  );
}

export function Growth({ comparison }: { comparison: NonNullable<ReportData["comparison"]> }) {
  return (
    <div className="grid grid-cols-1 gap-8">
      <p className="text-lg">
        {formatChange(comparison.diskDelta)} on disk from {comparison.scannedBefore.slice(0, 10)} to{" "}
        {comparison.scannedAfter.slice(0, 10)}.{" "}
        {comparison.differentRoots && `The older scan is of another folder, ${comparison.rootBefore}.`}
      </p>
      {comparison.folders.total === 0 ? (
        <p>No sizes changed.</p>
      ) : (
        <>
          <Changes title="Folder, by files directly inside" changes={comparison.folders.items} total={comparison.folders.total} />
          <Changes title="File" changes={comparison.files.items} total={comparison.files.total} />
        </>
      )}
    </div>
  );
}
