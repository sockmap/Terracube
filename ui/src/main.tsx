import { Component, type ReactNode } from "react";
import { createRoot } from "react-dom/client";
import { App } from "./App";
import { readReport } from "./data";
import "./styles.css";

function Notice({ title, text }: { title: string; text: string }) {
  return (
    <main className="mx-auto max-w-xl p-8">
      <h1 className="text-3xl font-black">{title}</h1>
      <p className="mt-2 text-lg">{text}</p>
    </main>
  );
}

class Guard extends Component<{ children: ReactNode }, { failed: boolean }> {
  state = { failed: false };
  static getDerivedStateFromError() {
    return { failed: true };
  }
  render() {
    return this.state.failed ? <Damaged /> : this.props.children;
  }
}

function Damaged() {
  return <Notice title="This report is damaged" text="Its scan data cannot be read. Create the report again with terracube report." />;
}

function Report() {
  const data = readReport(document.getElementById("terracube-data")?.textContent ?? "null");
  return data ? (
    <App data={data} />
  ) : (
    <Notice title="No scan in this page" text="Run terracube report <folder> --out <file.html> and open that file." />
  );
}

const container = document.getElementById("root");
if (container) {
  createRoot(container).render(
    <Guard>
      <Report />
    </Guard>,
  );
}
