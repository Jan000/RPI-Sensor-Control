<script lang="ts">
  import { api, type Relay } from '../lib/api';
  import { app } from '../lib/store.svelte';

  let { relay }: { relay: Relay } = $props();
  let busy = $state(false);

  const sourceLabel: Record<Relay['last_source'], string> = {
    startup: 'Start',
    user: 'Hand',
    rule: 'Regel',
    control: 'Regelkreis',
    safety: 'Sicherheit',
  };

  async function toggle(): Promise<void> {
    busy = true;
    await app.run(() => api.setRelay(relay.id, !relay.on));
    busy = false;
  }

  async function setMode(mode: Relay['mode']): Promise<void> {
    if (mode === relay.mode) return;
    busy = true;
    await app.run(() => api.setRelayMode(relay.id, mode));
    busy = false;
  }
</script>

<article class="card relay">
  <div class="head">
    <h2>{relay.name}</h2>
    <span class="muted source">{sourceLabel[relay.last_source]}</span>
  </div>

  <button
    class="switch"
    class:on={relay.on}
    disabled={busy}
    onclick={toggle}
    aria-pressed={relay.on}
    title="Schalten (wechselt in den Handbetrieb)"
  >
    <span class="knob"></span>
    <span class="label">{relay.on ? 'EIN' : 'AUS'}</span>
  </button>

  <div class="segmented" role="group" aria-label="Betriebsart">
    <button
      class:selected={relay.mode === 'auto'}
      disabled={busy}
      onclick={() => setMode('auto')}>Automatik</button
    >
    <button
      class:selected={relay.mode === 'manual'}
      disabled={busy}
      onclick={() => setMode('manual')}>Hand</button
    >
  </div>
</article>

<style>
  .relay {
    display: grid;
    gap: 10px;
  }

  .head {
    display: flex;
    justify-content: space-between;
    align-items: baseline;
  }

  h2 {
    margin: 0;
    font-size: 1rem;
  }

  .source {
    font-size: 0.8rem;
  }

  .switch {
    position: relative;
    display: flex;
    align-items: center;
    justify-content: center;
    height: 64px;
    border-radius: 32px;
    font-size: 1.3rem;
    font-weight: 700;
    letter-spacing: 0.05em;
    transition: background 0.15s;
  }

  .switch.on {
    background: var(--on);
    border-color: var(--on);
    color: #08140d;
  }

  .knob {
    position: absolute;
    left: 8px;
    width: 48px;
    height: 48px;
    border-radius: 50%;
    background: var(--text-dim);
    transition: left 0.15s;
  }

  .switch.on .knob {
    left: calc(100% - 56px);
    background: #08140d;
  }
</style>
