<script lang="ts">
  import type { Channel } from '../lib/api';
  import { formatValue } from '../lib/format';
  import { app } from '../lib/store.svelte';

  let { channel }: { channel: Channel } = $props();

  const rules = $derived(app.rules.filter((r) => r.channel_id === channel.id && r.enabled));
  const active = $derived(rules.some((r) => r.state === 'active'));
  const trend = $derived(app.trend[channel.id] ?? []);

  /** Mini-Verlauf der letzten Minuten als SVG-Pfad (Höhe 40, Breite 100). */
  const sparkline = $derived.by(() => {
    if (trend.length < 2) return '';
    const min = Math.min(...trend);
    const max = Math.max(...trend);
    const span = Math.max(max - min, 0.5);
    return trend
      .map((v, i) => {
        const x = (i / (trend.length - 1)) * 100;
        const y = 38 - ((v - min) / span) * 36;
        return `${i === 0 ? 'M' : 'L'}${x.toFixed(1)},${y.toFixed(1)}`;
      })
      .join('');
  });

  /** Nächste Schwelle für die Anzeige im Kachelfuß. */
  const thresholds = $derived(
    rules.map((r) => `${r.comparison === 'above' ? '>' : '<'} ${formatValue(r.threshold)}`),
  );
</script>

<article class="card tile" class:fault={channel.status === 'fault'} class:active>
  <header>
    <h2>{channel.name}</h2>
    {#if channel.status === 'fault'}
      <span class="badge fault">Störung</span>
    {:else if active}
      <span class="badge active">Regel aktiv</span>
    {/if}
  </header>

  <div class="value tabular">
    <span class="number">{formatValue(channel.value)}</span>
    <span class="unit">{channel.unit}</span>
  </div>

  {#if channel.status === 'fault'}
    <p class="error">{channel.error}</p>
  {:else}
    <svg class="spark" viewBox="0 0 100 40" preserveAspectRatio="none" aria-hidden="true">
      <path d={sparkline} />
    </svg>
  {/if}

  {#if thresholds.length > 0}
    <footer class="muted">Schwellen: {thresholds.join(' · ')}</footer>
  {/if}
</article>

<style>
  .tile {
    display: grid;
    /* minmax(0, …): Inhalte dürfen schrumpfen statt die Kachel zu sprengen */
    grid-template-columns: minmax(0, 1fr);
    gap: 6px;
    min-height: 170px;
    align-content: start;
  }

  header .badge {
    flex-shrink: 0;
  }

  .tile.active {
    border-color: var(--accent);
  }

  .tile.fault {
    border-color: var(--crit);
  }

  header {
    display: flex;
    justify-content: space-between;
    align-items: center;
    gap: 8px;
  }

  h2 {
    min-width: 0;
    margin: 0;
    font-size: 1rem;
    font-weight: 600;
    color: var(--text-dim);
    white-space: nowrap;
    overflow: hidden;
    text-overflow: ellipsis;
  }

  .value {
    display: flex;
    align-items: baseline;
    gap: 6px;
  }

  .number {
    font-size: 2.8rem;
    font-weight: 700;
    line-height: 1;
  }

  .fault .number {
    color: var(--text-dim);
  }

  .unit {
    font-size: 1.1rem;
    color: var(--text-dim);
  }

  .spark {
    width: 100%;
    height: 40px;
  }

  .spark path {
    fill: none;
    stroke: var(--accent);
    stroke-width: 1.5;
    vector-effect: non-scaling-stroke;
  }

  .error {
    margin: 0;
    overflow-wrap: anywhere;
    color: var(--crit);
    font-size: 0.85rem;
  }

  footer {
    font-size: 0.8rem;
  }

  @media (max-width: 700px) {
    .number {
      font-size: 2.1rem;
    }
    .tile {
      min-height: 140px;
    }
  }
</style>
