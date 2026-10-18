<script lang="ts">
  import { onDestroy } from 'svelte';

  import { app, type View } from '../lib/store.svelte';

  const tabs: { view: View; label: string; icon: string }[] = [
    { view: 'overview', label: 'Übersicht', icon: 'M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z' },
    { view: 'history', label: 'Verlauf', icon: 'M3 20h18M4 16l5-6 4 3 7-8' },
    { view: 'rules', label: 'Regeln', icon: 'M4 6h10M4 12h16M4 18h7M17 4v4M20 16v4' },
    { view: 'settings', label: 'System', icon: 'M12 2v3M12 19v3M4.2 4.2l2.1 2.1M17.7 17.7l2.1 2.1M2 12h3M19 12h3M4.2 19.8l2.1-2.1M17.7 6.3l2.1-2.1M12 8a4 4 0 1 0 0 8 4 4 0 0 0 0-8z' },
  ];

  let now = $state(new Date());
  const timer = setInterval(() => (now = new Date()), 10_000);
  onDestroy(() => clearInterval(timer));

  const openAlarms = $derived(app.alarms.filter((a) => !a.acked_at).length);
</script>

<header>
  <div class="brand">
    <svg viewBox="0 0 32 32" aria-hidden="true">
      <path d="M11 6h10M13 6v6.5a8 8 0 1 0 6 0V6M10.5 21h11" />
    </svg>
    <span>Destillator</span>
  </div>

  <nav>
    {#each tabs as tab (tab.view)}
      <button
        class:selected={app.view === tab.view}
        onclick={() => app.navigate(tab.view)}
        aria-current={app.view === tab.view ? 'page' : undefined}
      >
        <svg viewBox="0 0 24 24" aria-hidden="true"><path d={tab.icon} /></svg>
        <span>{tab.label}</span>
      </button>
    {/each}
  </nav>

  <div class="status">
    {#if openAlarms > 0}
      <button class="alarm" onclick={() => app.navigate('overview')}>
        ⚠ {openAlarms}
      </button>
    {/if}
    <span
      class="dot"
      class:online={app.connected}
      title={app.connected ? 'Verbunden' : 'Verbindung unterbrochen'}
    ></span>
    <span class="clock tabular"
      >{now.toLocaleTimeString('de-DE', { hour: '2-digit', minute: '2-digit' })}</span
    >
  </div>
</header>

<style>
  header {
    display: flex;
    align-items: center;
    gap: var(--gap);
    padding: 8px var(--gap);
    padding-top: calc(8px + env(safe-area-inset-top));
    background: var(--surface);
    border-bottom: 1px solid var(--border);
  }

  .brand {
    display: flex;
    align-items: center;
    gap: 8px;
    font-weight: 700;
    font-size: 1.1rem;
  }

  .brand svg {
    width: 28px;
    height: 28px;
    fill: none;
    stroke: var(--accent);
    stroke-width: 2.4;
    stroke-linecap: round;
  }

  nav {
    display: flex;
    gap: 6px;
    flex: 1;
    justify-content: center;
  }

  nav button {
    display: flex;
    align-items: center;
    gap: 8px;
    border-color: transparent;
    background: transparent;
    color: var(--text-dim);
  }

  nav button.selected {
    background: var(--surface-2);
    border-color: var(--border);
    color: var(--text);
  }

  nav svg {
    width: 22px;
    height: 22px;
    fill: none;
    stroke: currentColor;
    stroke-width: 2;
    stroke-linecap: round;
    stroke-linejoin: round;
  }

  .status {
    display: flex;
    align-items: center;
    gap: 12px;
  }

  .alarm {
    min-height: 40px;
    border-color: var(--crit);
    color: var(--crit);
    font-weight: 700;
  }

  .dot {
    width: 12px;
    height: 12px;
    border-radius: 50%;
    background: var(--crit);
  }

  .dot.online {
    background: var(--ok);
  }

  .clock {
    font-size: 1.1rem;
    font-weight: 600;
  }

  /* Handy: Navigation als Leiste unten, nur Symbole */
  @media (max-width: 700px) {
    .brand span {
      display: none;
    }
    nav {
      position: fixed;
      left: 0;
      right: 0;
      bottom: 0;
      z-index: 50;
      padding: 6px 6px calc(6px + env(safe-area-inset-bottom));
      background: var(--surface);
      border-top: 1px solid var(--border);
      justify-content: space-around;
    }
    nav button {
      flex-direction: column;
      gap: 2px;
      font-size: 0.75rem;
      padding: 4px 8px;
    }
    :global(main) {
      padding-bottom: 96px !important;
    }
  }
</style>
