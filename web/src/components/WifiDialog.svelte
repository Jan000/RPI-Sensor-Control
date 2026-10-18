<script lang="ts">
  import { onMount } from 'svelte';

  import {
    ApiError,
    api,
    isKiosk,
    lastConnectAt,
    waitForConnectResult,
    type WifiNetwork,
  } from '../lib/api';
  import { app } from '../lib/store.svelte';
  import OnScreenKeyboard from './OnScreenKeyboard.svelte';
  import SignalIcon from './SignalIcon.svelte';

  const kiosk = isKiosk();
  const wifi = $derived(app.status?.network.wifi);
  const ethernet = $derived(app.status?.network.ethernet);

  let networks = $state<WifiNetwork[]>([]);
  let scanning = $state(false);
  let noAdapter = $state(false);
  let selected = $state<WifiNetwork | null>(null);
  let password = $state('');
  let showPassword = $state(false);
  let busy = $state<string | null>(null);
  let error = $state<string | null>(null);

  async function load(rescan: boolean): Promise<void> {
    scanning = true;
    error = null;
    try {
      networks = await api.wifiNetworks(rescan);
      noAdapter = false;
    } catch (e) {
      if (e instanceof ApiError && e.status === 503) noAdapter = true;
      else error = e instanceof Error ? e.message : 'Suche fehlgeschlagen';
    }
    scanning = false;
  }

  onMount(() => {
    // Erst die bekannten Ergebnisse sofort zeigen, dann neu suchen.
    void load(false).then(() => {
      if (!noAdapter) void load(true);
    });
  });

  function choose(n: WifiNetwork): void {
    if (!n.supported) {
      app.notify('Dieses Netz verwendet WEP oder WPA-Enterprise – nicht unterstützt.', true);
      return;
    }
    selected = n;
    password = '';
    showPassword = false;
    error = null;
  }

  async function connect(): Promise<void> {
    if (!selected || !canConnect) return;
    const ssid = selected.ssid;
    busy = `Verbinde mit „${ssid}“ …`;
    error = null;
    try {
      const previous = await lastConnectAt();
      const res = await api.wifiConnect(ssid, selected.secured ? password : '');
      if ('pending' in res) {
        // Hotspot war aktiv: Verbindung läuft im Hintergrund.
        busy = `Verbinde mit „${ssid}“ – Einrichtungs-WLAN wird dafür beendet …`;
        const result = await waitForConnectResult(ssid, previous);
        if (!result || !result.ok) {
          throw new Error(result?.message ?? 'Keine Rückmeldung – Verbindung fehlgeschlagen?');
        }
      }
      app.notify(`Verbunden mit „${ssid}“`);
      selected = null;
      password = '';
      await Promise.all([app.refreshStatus(), load(false)]);
    } catch (e) {
      error = e instanceof Error ? e.message : 'Verbindung fehlgeschlagen';
      await app.refreshStatus();
    }
    busy = null;
  }

  async function toggleAccessPoint(active: boolean): Promise<void> {
    busy = active ? 'Starte Einrichtungs-Hotspot …' : 'Beende Hotspot …';
    error = null;
    try {
      await api.setAccessPoint(active);
      await app.refreshStatus();
      if (!active) await load(true);
    } catch (e) {
      error = e instanceof Error ? e.message : 'Fehlgeschlagen';
    }
    busy = null;
  }

  async function forget(n: WifiNetwork): Promise<void> {
    busy = `Entferne „${n.ssid}“ …`;
    error = null;
    try {
      await api.wifiForget(n.ssid);
      app.notify(`Profil „${n.ssid}“ gelöscht`);
      selected = null;
      await Promise.all([app.refreshStatus(), load(false)]);
    } catch (e) {
      error = e instanceof Error ? e.message : 'Löschen fehlgeschlagen';
    }
    busy = null;
  }

  const canConnect = $derived(
    selected !== null && (!selected.secured || (password.length >= 8 && password.length <= 63)),
  );

  function close(): void {
    app.wifiDialogOpen = false;
  }
</script>

<div class="backdrop" role="presentation" onclick={close}></div>
<div class="dialog card" role="dialog" aria-modal="true" aria-label="WLAN einrichten">
  <header>
    <h2>WLAN</h2>
    <button class="ghost" onclick={close} aria-label="Schließen">✕</button>
  </header>

  {#if busy}
    <div class="busy">
      <span class="spinner" aria-hidden="true"></span>
      <p>{busy}</p>
      <p class="muted">Das kann bis zu einer Minute dauern.</p>
    </div>
  {:else if selected}
    <!-- Verbindungsdialog für ein gewähltes Netz -->
    <div class="connect">
      <div class="target">
        <SignalIcon kind="wifi" signal={selected.signal} />
        <strong>{selected.ssid}</strong>
        {#if selected.secured}<span class="muted">🔒 gesichert</span>{/if}
      </div>

      {#if selected.secured}
        <div class="password">
          <input
            type={showPassword ? 'text' : 'password'}
            bind:value={password}
            placeholder="WLAN-Passwort"
            autocomplete="off"
            autocapitalize="off"
            spellcheck="false"
            inputmode={kiosk ? 'none' : undefined}
            aria-label="WLAN-Passwort"
          />
          <button type="button" onclick={() => (showPassword = !showPassword)}>
            {showPassword ? 'Verbergen' : 'Anzeigen'}
          </button>
        </div>
      {/if}

      {#if error}<p class="error">{error}</p>{/if}

      {#if kiosk && selected.secured}
        <OnScreenKeyboard bind:value={password} onenter={connect} enterLabel="Verbinden" />
      {/if}

      <div class="buttons">
        <button onclick={() => (selected = null)}>Zurück</button>
        {#if selected.known}
          <button class="danger" onclick={() => selected && forget(selected)}>Vergessen</button>
        {/if}
        <button class="primary" disabled={!canConnect} onclick={connect}>Verbinden</button>
      </div>
    </div>
  {:else}
    <!-- Status und Netzliste -->
    <div class="status">
      {#if wifi?.connected}
        <SignalIcon kind="wifi" signal={wifi.signal} />
        <div>
          <strong>{wifi.ssid ?? 'Verbunden'}</strong>
          <span class="muted">{wifi.signal ?? 0} % · {wifi.ip ?? 'keine IP'}</span>
        </div>
      {:else}
        <SignalIcon kind="offline" />
        <div>
          <strong>Nicht mit einem WLAN verbunden</strong>
          {#if ethernet?.connected}
            <span class="muted">Netzwerkkabel aktiv · {ethernet.ip ?? ''}</span>
          {/if}
        </div>
      {/if}
    </div>

    {#if noAdapter}
      <div class="notice">
        <strong>Kein WLAN-Adapter erkannt.</strong>
        <p class="muted">
          Der USB-WLAN-Stick wird vom System nicht als Netzwerkgerät erkannt (Treiber fehlt
          oder Stromversorgung reicht nicht aus). Bis dahin ist nur das Netzwerkkabel nutzbar.
        </p>
      </div>
    {:else}
      {#if error}<p class="error">{error}</p>{/if}
      <ul class="list" aria-label="Gefundene Netze">
        {#each networks as n (n.ssid)}
          <li>
            <button class="network" class:active={n.active} disabled={!n.supported} onclick={() => choose(n)}>
              <SignalIcon kind="wifi" signal={n.signal} />
              <span class="ssid">{n.ssid}</span>
              {#if n.active}
                <span class="badge ok">Verbunden</span>
              {:else if n.known}
                <span class="badge">Gespeichert</span>
              {/if}
              {#if !n.supported}
                <span class="badge">nicht unterstützt</span>
              {/if}
              {#if n.secured}<span class="lock" aria-label="gesichert">🔒</span>{/if}
            </button>
          </li>
        {:else}
          <li class="muted empty">{scanning ? 'Suche Netze …' : 'Keine Netze gefunden.'}</li>
        {/each}
      </ul>
      <div class="buttons">
        {#if app.status?.ap.enabled}
          <button onclick={() => toggleAccessPoint(!app.status?.ap.active)}>
            {app.status?.ap.active ? 'Hotspot beenden' : 'Einrichtungs-Hotspot starten'}
          </button>
        {/if}
        <button disabled={scanning || app.status?.ap.active} onclick={() => load(true)}>
          {scanning ? 'Suche …' : 'Neu suchen'}
        </button>
      </div>
      {#if app.status?.ap.active}
        <p class="muted hint">
          Während der Hotspot läuft, ist keine Suche möglich – angezeigt werden die zuletzt
          gefundenen Netze.
        </p>
      {/if}
    {/if}
  {/if}
</div>

<style>
  .backdrop {
    position: fixed;
    inset: 0;
    background: rgb(0 0 0 / 0.55);
    z-index: 60;
  }

  .dialog {
    position: fixed;
    inset: 8px;
    max-width: 760px;
    margin: 0 auto;
    z-index: 61;
    display: flex;
    flex-direction: column;
    gap: 10px;
    overflow-y: auto;
  }

  header {
    display: flex;
    justify-content: space-between;
    align-items: center;
  }

  h2 {
    margin: 0;
  }

  .status,
  .target {
    display: flex;
    align-items: center;
    gap: 12px;
  }

  .status div {
    display: grid;
  }

  .list {
    list-style: none;
    margin: 0;
    padding: 0;
    display: grid;
    gap: 6px;
    align-content: start;
    overflow-y: auto;
    flex: 1;
    min-height: 0;
  }

  .network {
    display: flex;
    align-items: center;
    gap: 12px;
    width: 100%;
    text-align: left;
  }

  .network.active {
    border-color: var(--ok);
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
    padding: 16px;
    text-align: center;
  }

  .connect {
    display: grid;
    gap: 10px;
  }

  .password {
    display: flex;
    gap: 8px;
  }

  .buttons {
    display: flex;
    gap: 8px;
    justify-content: flex-end;
  }

  .hint {
    margin: 0;
    font-size: 0.85rem;
  }

  .error {
    margin: 0;
    color: var(--crit);
  }

  .notice {
    padding: 14px;
    border-radius: 10px;
    background: var(--surface-2);
  }

  .notice p {
    margin: 6px 0 0;
  }

  .busy {
    display: grid;
    place-items: center;
    gap: 6px;
    padding: 40px 0;
    text-align: center;
  }

  .busy p {
    margin: 0;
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
