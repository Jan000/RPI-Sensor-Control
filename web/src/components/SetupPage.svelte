<script lang="ts">
  // Einrichtungsseite im Hotspot (Handy, ohne Zugangs-Token): Heim-WLAN wählen und verbinden.
  import { onMount } from 'svelte';

  import {
    api,
    lastConnectAt,
    waitForConnectResult,
    type Status,
    type WifiNetwork,
  } from '../lib/api';
  import SignalIcon from './SignalIcon.svelte';

  type Phase = 'select' | 'password' | 'connecting' | 'done' | 'failed';

  let status = $state<Status | null>(null);
  let networks = $state<WifiNetwork[]>([]);
  let loading = $state(true);
  let phase = $state<Phase>('select');
  let selected = $state<WifiNetwork | null>(null);
  let password = $state('');
  let showPassword = $state(false);
  let message = $state('');

  async function load(): Promise<void> {
    loading = true;
    try {
      [status, networks] = await Promise.all([api.status(), api.wifiNetworks(false)]);
    } catch (e) {
      message = e instanceof Error ? e.message : 'Keine Verbindung zum Destillator';
    }
    loading = false;
  }

  onMount(() => void load());

  function choose(n: WifiNetwork): void {
    if (!n.supported) return;
    selected = n;
    password = '';
    message = '';
    phase = n.secured ? 'password' : 'connecting';
    if (!n.secured) void connect();
  }

  const valid = $derived(
    selected !== null && (!selected.secured || (password.length >= 8 && password.length <= 63)),
  );

  async function connect(): Promise<void> {
    if (!selected) return;
    const ssid = selected.ssid;
    phase = 'connecting';
    const previous = await lastConnectAt();
    try {
      const res = await api.wifiConnect(ssid, selected.secured ? password : '');
      if (!('pending' in res)) {
        phase = 'done';
        return;
      }
    } catch (e) {
      message = e instanceof Error ? e.message : 'Verbindung fehlgeschlagen';
      phase = 'failed';
      return;
    }
    // Der Hotspot ist jetzt aus. Klappt die Verbindung nicht, kommt er zurück und das Handy
    // verbindet sich (meist) automatisch wieder – dann ist das Ergebnis abrufbar.
    const result = await waitForConnectResult(ssid, previous);
    if (result && !result.ok) {
      message = result.message;
      phase = 'failed';
      void load();
    } else {
      phase = 'done';
    }
  }
</script>

<main class="setup">
  <header>
    <svg viewBox="0 0 32 32" aria-hidden="true"><path d="M11 6h10M13 6v6.5a8 8 0 1 0 6 0V6M10.5 21h11" /></svg>
    <h1>Destillator einrichten</h1>
  </header>

  {#if phase === 'select'}
    <p class="muted">Mit welchem WLAN soll sich der Destillator verbinden?</p>
    {#if message}<p class="error">{message}</p>{/if}
    <ul>
      {#each networks as n (n.ssid)}
        <li>
          <button class="network" disabled={!n.supported} onclick={() => choose(n)}>
            <SignalIcon kind="wifi" signal={n.signal} />
            <span class="ssid">{n.ssid}</span>
            {#if !n.supported}<span class="badge">nicht unterstützt</span>{/if}
            {#if n.secured}<span aria-label="gesichert">🔒</span>{/if}
          </button>
        </li>
      {:else}
        <li class="muted empty">
          {loading ? 'Lade Netze …' : 'Keine Netze bekannt. Den Hotspot am Display beenden und neu starten, um erneut zu suchen.'}
        </li>
      {/each}
    </ul>
    <button onclick={load} disabled={loading}>Aktualisieren</button>
  {:else if phase === 'password' && selected}
    <form
      onsubmit={(e) => {
        e.preventDefault();
        void connect();
      }}
    >
      <p>Passwort für <strong>{selected.ssid}</strong>:</p>
      <input
        type={showPassword ? 'text' : 'password'}
        bind:value={password}
        autocomplete="off"
        autocapitalize="off"
        spellcheck="false"
        placeholder="WLAN-Passwort"
        aria-label="WLAN-Passwort"
      />
      <label class="check">
        <input type="checkbox" bind:checked={showPassword} /> Passwort anzeigen
      </label>
      <div class="buttons">
        <button type="button" onclick={() => (phase = 'select')}>Zurück</button>
        <button class="primary" type="submit" disabled={!valid}>Verbinden</button>
      </div>
    </form>
  {:else if phase === 'connecting'}
    <div class="center">
      <span class="spinner" aria-hidden="true"></span>
      <p>Der Destillator verbindet sich mit <strong>{selected?.ssid}</strong> …</p>
      <p class="muted">
        Das Einrichtungs-WLAN wird dafür kurz abgeschaltet. Klappt die Verbindung nicht, ist es
        nach etwa einer Minute wieder da – dann erscheint hier der Grund.
      </p>
    </div>
  {:else if phase === 'done'}
    <div class="center">
      <p class="ok">✓ Eingerichtet</p>
      <p>
        Der Destillator ist jetzt mit <strong>{selected?.ssid}</strong> verbunden (sonst zeigt das
        Display den Hotspot erneut an). Das Handy kann wieder ins normale WLAN wechseln.
      </p>
    </div>
  {:else}
    <div class="center">
      <p class="error">{message || 'Verbindung fehlgeschlagen'}</p>
      <button class="primary" onclick={() => (phase = selected?.secured ? 'password' : 'select')}>
        Erneut versuchen
      </button>
      <button onclick={() => (phase = 'select')}>Anderes Netz</button>
    </div>
  {/if}

  {#if status?.network.ethernet.connected}
    <p class="muted small">Netzwerkkabel ist verbunden ({status.network.ethernet.ip}).</p>
  {/if}
</main>

<style>
  .setup {
    max-width: 520px;
    margin: 0 auto;
    padding: 16px;
    padding-bottom: calc(16px + env(safe-area-inset-bottom));
    display: grid;
    gap: 14px;
  }

  header {
    display: flex;
    align-items: center;
    gap: 10px;
  }

  header svg {
    width: 32px;
    height: 32px;
    fill: none;
    stroke: var(--accent);
    stroke-width: 2.4;
    stroke-linecap: round;
  }

  h1 {
    margin: 0;
    font-size: 1.3rem;
  }

  p {
    margin: 0;
  }

  ul {
    list-style: none;
    margin: 0;
    padding: 0;
    display: grid;
    gap: 6px;
  }

  .network {
    display: flex;
    align-items: center;
    gap: 12px;
    width: 100%;
    text-align: left;
  }

  .ssid {
    flex: 1;
    min-width: 0;
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
    font-weight: 600;
  }

  .empty {
    padding: 12px 0;
  }

  form {
    display: grid;
    gap: 12px;
  }

  .check {
    display: flex;
    align-items: center;
    gap: 8px;
  }

  .buttons {
    display: flex;
    gap: 8px;
    justify-content: flex-end;
  }

  .center {
    display: grid;
    gap: 12px;
    justify-items: center;
    text-align: center;
    padding: 24px 0;
  }

  .ok {
    font-size: 1.4rem;
    font-weight: 700;
    color: var(--ok);
  }

  .error {
    color: var(--crit);
  }

  .small {
    font-size: 0.85rem;
  }

  .spinner {
    width: 40px;
    height: 40px;
    border: 4px solid var(--border);
    border-top-color: var(--accent);
    border-radius: 50%;
    animation: spin 0.9s linear infinite;
  }

  @keyframes spin {
    to {
      transform: rotate(360deg);
    }
  }
</style>
