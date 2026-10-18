<script lang="ts">
  // WLAN-Signalstärke (0-4 Bögen), Netzwerkkabel oder „offline“.
  let {
    kind,
    signal = null,
  }: { kind: 'wifi' | 'ethernet' | 'offline'; signal?: number | null } = $props();

  const bars = $derived(
    signal === null ? 0 : signal >= 75 ? 4 : signal >= 50 ? 3 : signal >= 25 ? 2 : 1,
  );
  // Bögen von innen (Punkt) nach außen
  const arcs = [
    'M12 19.5a1.5 1.5 0 1 0 0.01 0',
    'M8.5 16a5 5 0 0 1 7 0',
    'M5.5 12.8a9.3 9.3 0 0 1 13 0',
    'M2.5 9.5a13.5 13.5 0 0 1 19 0',
  ];
</script>

<svg viewBox="0 0 24 24" class="icon {kind}" aria-hidden="true">
  {#if kind === 'wifi'}
    {#each arcs as d, i (i)}
      <path {d} class:off={i >= bars} />
    {/each}
  {:else if kind === 'ethernet'}
    <path d="M7 3h10v6h3v8h-4v4H8v-4H4V9h3z M9 17v-3 M12 17v-3 M15 17v-3" />
  {:else}
    {#each arcs as d, i (i)}
      <path {d} class="off" />
    {/each}
    <path d="M4 4l16 16" class="cross" />
  {/if}
</svg>

<style>
  .icon {
    width: 26px;
    height: 26px;
    fill: none;
    stroke: currentColor;
    stroke-width: 2.2;
    stroke-linecap: round;
    stroke-linejoin: round;
  }

  .off {
    opacity: 0.25;
  }

  .cross {
    stroke: var(--crit);
  }
</style>
