<script lang="ts">
  import uPlot from 'uplot';
  import 'uplot/dist/uPlot.min.css';

  import type { HistoryPoint } from '../lib/api';

  let { series }: { series: { id: string; label: string; points: HistoryPoint[] }[] } = $props();

  const colors = ['#f0a23b', '#5aa9e6', '#3fbf7f', '#e46fd0', '#f0573b', '#c9d36a'];
  let container: HTMLDivElement;
  let plot: uPlot | undefined;

  /** Zeitreihen mit unterschiedlichen Zeitstempeln auf eine gemeinsame X-Achse legen. */
  function toAligned(): uPlot.AlignedData {
    const times = [...new Set(series.flatMap((s) => s.points.map((p) => p[0])))].sort(
      (a, b) => a - b,
    );
    const index = new Map(times.map((t, i) => [t, i]));
    const columns = series.map((s) => {
      const col: (number | null)[] = new Array<number | null>(times.length).fill(null);
      for (const [ts, avg] of s.points) col[index.get(ts)!] = avg;
      return col;
    });
    return [times.map((t) => t / 1000), ...columns];
  }

  function options(width: number, height: number): uPlot.Options {
    const style = getComputedStyle(document.documentElement);
    const grid = { stroke: style.getPropertyValue('--border'), width: 1 };
    const axis = { stroke: style.getPropertyValue('--text-dim'), grid, ticks: grid };
    return {
      width,
      height,
      series: [
        {},
        ...series.map((s, i) => ({
          label: s.label,
          stroke: colors[i % colors.length],
          width: 2,
          spanGaps: false,
          value: (_u: uPlot, v: number | null) => (v === null ? '–' : v.toFixed(1)),
        })),
      ],
      axes: [axis, { ...axis, size: 56 }],
      cursor: { drag: { x: true, y: false } },
      legend: { live: true },
    };
  }

  $effect(() => {
    const data = toAligned();
    const { width, height } = container.getBoundingClientRect();
    plot?.destroy();
    plot = new uPlot(options(width, Math.max(height - 40, 240)), data, container);
    const observer = new ResizeObserver(([entry]) => {
      if (entry) plot?.setSize({ width: entry.contentRect.width, height: Math.max(entry.contentRect.height - 40, 240) });
    });
    observer.observe(container);
    return () => {
      observer.disconnect();
      plot?.destroy();
      plot = undefined;
    };
  });
</script>

<div class="chart" bind:this={container}></div>

<style>
  .chart {
    width: 100%;
    height: 100%;
    min-height: 300px;
  }

  .chart :global(.u-legend) {
    color: var(--text);
    font-size: 0.85rem;
  }
</style>
