const rings = Array.from({ length: 9 }, (_, index) => index + 1);

function ring(level: number, centreX: number, centreY: number, seed: number): string {
  const points = Array.from({ length: 48 }, (_, step) => {
    const angle = (step / 48) * Math.PI * 2;
    const wave = 1 + 0.16 * Math.sin(angle * 3 + seed) + 0.08 * Math.sin(angle * 5 + seed * 2 + level * 0.25);
    const radius = level * 21 * wave;
    return `${(centreX + Math.cos(angle) * radius * 1.7).toFixed(1)} ${(centreY + Math.sin(angle) * radius).toFixed(1)}`;
  });
  return `M${points.join("L")}Z`;
}

export function Contours() {
  return (
    <svg
      aria-hidden="true"
      className="pointer-events-none absolute inset-0 h-full w-full"
      viewBox="0 0 1200 220"
      preserveAspectRatio="xMaxYMid slice"
      fill="none"
      stroke="var(--color-line)"
    >
      {rings.map((level) => (
        <path key={level} d={ring(level, 1000, 90, 1)} strokeWidth={level % 4 === 0 ? 2 : 1} />
      ))}
      {rings.slice(0, 6).map((level) => (
        <path key={level} d={ring(level, 560, 200, 4)} strokeWidth={level % 4 === 0 ? 2 : 1} />
      ))}
    </svg>
  );
}
