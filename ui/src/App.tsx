import {
  MountainsIcon,
  ClockCounterClockwiseIcon,
  CopyIcon,
  FileIcon,
  FolderOpenIcon,
  LockIcon,
  ShapesIcon,
  TrendUpIcon,
  type Icon,
} from "@phosphor-icons/react";
import { useMemo, useState, type ReactNode } from "react";
import { accent, ageColours, context } from "./colours";
import { Contours } from "./Contours";
import { buildTree, pathTo, type ReportData, type TreeNode } from "./data";
import { formatBytes, formatCount } from "./format";
import { Ages, Contents, Duplicates, Growth, Issues, Largest, Types } from "./Panels";
import { Treemap } from "./Treemap";

interface Panel {
  key: string;
  label: string;
  icon: Icon;
  content: () => ReactNode;
}

function Swatch({ colour, label }: { colour: string; label: string }) {
  return (
    <li className="flex items-center gap-1.5">
      <span className="size-3.5" style={{ background: colour }} />
      {label}
    </li>
  );
}

export function App({ data }: { data: ReportData }) {
  const root = useMemo(() => buildTree(data.tree), [data]);
  const [folder, setFolder] = useState<TreeNode>(root);
  const [group, setGroup] = useState<number | null>(null);
  const [panel, setPanel] = useState("contents");
  const { summary, duplicates, comparison } = data;

  const panels: Panel[] = [
    { key: "contents", label: "Contents", icon: FolderOpenIcon, content: () => <Contents folder={folder} onOpen={setFolder} /> },
    { key: "largest", label: "Largest files", icon: FileIcon, content: () => <Largest data={data} /> },
    { key: "types", label: "File types", icon: ShapesIcon, content: () => <Types data={data} /> },
    { key: "ages", label: "Age", icon: ClockCounterClockwiseIcon, content: () => <Ages data={data} /> },
    { key: "issues", label: `Not read (${formatCount(data.issues.total)})`, icon: LockIcon, content: () => <Issues {...data.issues} /> },
  ];
  if (duplicates) {
    panels.push({ key: "duplicates", label: "Duplicates", icon: CopyIcon, content: () => <Duplicates duplicates={duplicates} /> });
  }
  if (comparison) {
    panels.push({ key: "growth", label: "Growth", icon: TrendUpIcon, content: () => <Growth comparison={comparison} /> });
  }
  const current = panels.find((candidate) => candidate.key === panel) ?? panels[0];

  return (
    <>
      <header className="relative overflow-hidden border-b-4 border-ink">
        <Contours />
        <div className="relative flex flex-wrap items-end justify-between gap-x-10 gap-y-3 px-4 py-5 sm:px-6">
          <div>
            <p className="flex items-center gap-2 font-extrabold text-clay">
              <MountainsIcon weight="duotone" size={22} aria-hidden="true" /> Terracube
            </p>
            <h1 className="text-2xl font-black break-all sm:text-3xl">{summary.root}</h1>
            <p className="text-soil">Scanned {summary.scannedAt.slice(0, 16).replace("T", " ")} UTC</p>
          </div>
          <div className="bg-sand/85 px-2">
            <p className="text-4xl font-black sm:text-5xl">{formatBytes(summary.diskSize)}</p>
            <p>
              on disk, {formatBytes(summary.logicalSize)} in {formatCount(summary.files)} files and{" "}
              {formatCount(summary.folders)} folders
            </p>
          </div>
        </div>
      </header>
      <main>
        <div className="flex flex-wrap items-center gap-x-6 gap-y-2 px-4 py-2.5 sm:px-6">
          <nav aria-label="Folder" className="flex flex-wrap items-center gap-1 font-bold">
            {pathTo(folder).map((node, index, chain) => (
              <span key={node.id} className="flex items-center gap-1">
                {index > 0 && <span aria-hidden="true">\</span>}
                <button
                  type="button"
                  className="break-all underline disabled:no-underline"
                  disabled={index === chain.length - 1}
                  onClick={() => setFolder(node)}
                >
                  {node.name || "Whole scan"}
                </button>
              </span>
            ))}
          </nav>
          <label className="flex items-center gap-2 text-sm sm:ml-auto">
            Colour by
            <select
              className="border-2 border-ink bg-sand px-2 py-1 font-bold"
              value={group ?? "age"}
              onChange={(event) => setGroup(event.target.value === "age" ? null : Number(event.target.value))}
            >
              <option value="age">Age</option>
              {data.types.groups.map((type, index) => (
                <option key={type.key} value={index}>
                  {type.label}
                </option>
              ))}
            </select>
          </label>
        </div>
        <Treemap folder={folder} group={group} onOpen={setFolder} />
        <ul aria-label="Legend" className="flex flex-wrap gap-x-4 gap-y-1 border-b-4 border-ink px-4 py-2.5 text-sm sm:px-6">
          {group === null ? (
            data.ages.map((band, index) => <Swatch key={band.key} colour={ageColours[index] ?? context} label={band.label} />)
          ) : (
            <Swatch colour={accent} label={data.types.groups[group]?.label ?? ""} />
          )}
          <Swatch colour={context} label={group === null ? "Folders and grouped items" : "Everything else"} />
        </ul>
        <div className="grid gap-6 px-4 py-6 sm:px-6 lg:grid-cols-[13rem_1fr]">
          <nav aria-label="Details" className="flex flex-wrap content-start gap-1 lg:flex-col">
            {panels.map((item) => (
              <button
                key={item.key}
                type="button"
                aria-pressed={item === current}
                className="flex items-center gap-2 px-3 py-2 text-left font-bold hover:bg-dune aria-pressed:bg-ink aria-pressed:text-[#fff8e8]"
                onClick={() => setPanel(item.key)}
              >
                <item.icon weight="duotone" size={20} aria-hidden="true" />
                {item.label}
              </button>
            ))}
          </nav>
          <section aria-label={current?.label} className="min-w-0">
            {current?.content()}
          </section>
        </div>
      </main>
    </>
  );
}
