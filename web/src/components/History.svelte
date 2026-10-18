<script lang="ts">
  import { untrack } from 'svelte';

  import { api, type HistoryPoint } from '../lib/api';
  import { app } from '../lib/store.svelte';
  import Chart from './Chart.svelte';

  const ranges = [
    { label: '1 h', ms: 3_600_000 },
    { label: '6 h', ms: 6 * 3_600_000 },
    { label: '24 h', ms: 24 * 3_600_000 },
    { label: '7 Tage', ms: 7 * 86_400_000 },
    { label: '30 Tage', ms: 30 * 86_400_000 },
  ];

  let range = $state(ranges[0]!.ms);
  let selected = $state<string[]>([]);
  let series = $state<{ id: string; label: string; points: HistoryPoint[] }[]>([]);
  let loading = $state(false);

  // Standard: alle Temperaturkanäle
  $effect(() => {
    if (selected.length === 0 && app.channels.length > 0) {
      selected = app.channels.filter((c) => c.quantity === 'temperature').map((c) => c.id);
    }
  });

  function toggle(id: string): void {
    selected = selected.includes(id) ? selected.filter((s) => s !== id) : [...selected, id];
  }

  async function load(ids: string[], span: number): Promise<void> {
    loading = true;
    const to = Date.now();
    const result = await app.run(() =>
      Promise.all(
        ids.map(async (id) => {
          const c = app.channel(id);
          const { points } = await api.history(id, to - span, to);
          return { id, label: c ? `${c.name} (${c.unit})` : id, points };
        }),
      ),
    );
    if (result) series = result;
    loading = false;
  }

  // Neu laden bei geänderter Auswahl/Zeitraum (nicht bei jedem Live-Messwert).
  $effect(() => {
    const ids = selected;
    const span = range;
    untrack(() => void load(ids, span));
    const timer = setInterval(() => void load(ids, span), 30_000);
    return () => clearInterval(timer);
  });
</script>

<div class="history">
  <div class="controls">
    <div class="chips" role="group" aria-label="Kanäle">
      {#each app.channels as c (c.id)}
        <button class:selected={selected.includes(c.id)} onclick={() => toggle(c.id)}>
          {c.name}
        </button>
      {/each}
    </div>
    <div class="segmented" role="group" aria-label="Zeitraum">
      {#each ranges as r (r.ms)}
        <button class:selected={range === r.ms} onclick={() => (range = r.ms)}>{r.label}</button>
      {/each}
    </div>
  </div>

  <div class="card chart" class:loading>
    {#if series.length > 0}
      <Chart {series} />
    {:else}
      <p class="muted">Kanäle auswählen.</p>
    {/if}
  </div>
</div>

<style>
  .history {
    display: grid;
    grid-template-rows: auto 1fr;
    gap: var(--gap);
    height: 100%;
  }

  .controls {
    display: flex;
    flex-wrap: wrap;
    gap: var(--gap);
    justify-content: space-between;
  }

  .chips {
    display: flex;
    flex-wrap: wrap;
    gap: 6px;
  }

  .chips button {
    min-height: 44px;
    border-radius: 999px;
  }

  .chips button.selected {
    border-color: var(--accent);
    color: var(--accent);
  }

  .chart {
    min-height: 320px;
    padding: 8px;
  }

  .chart.loading {
    opacity: 0.7;
  }
</style>
