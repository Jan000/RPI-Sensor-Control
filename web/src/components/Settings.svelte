<script lang="ts">
  import { onMount } from 'svelte';

  import { api, type SystemInfo, type TokenInfo } from '../lib/api';
  import { formatDateTime, formatDuration, formatValue } from '../lib/format';
  import { app } from '../lib/store.svelte';

  let system = $state<SystemInfo | null>(null);
  let tokens = $state<TokenInfo[]>([]);
  let newTokenName = $state('');
  let createdToken = $state<string | null>(null);
  let names = $state<Record<string, string>>({});

  onMount(() => {
    void refresh();
    for (const c of app.channels) names[c.id] = c.name;
    for (const r of app.relays) names[r.id] = r.name;
  });

  async function refresh(): Promise<void> {
    system = (await app.run(() => api.system())) ?? null;
    tokens = (await app.run(() => api.tokens())) ?? [];
  }

  async function rename(kind: 'channel' | 'relay', id: string): Promise<void> {
    const name = names[id]?.trim();
    if (!name) return;
    await app.run<unknown>(
      () => (kind === 'channel' ? api.renameChannel(id, name) : api.renameRelay(id, name)),
      'Name gespeichert',
    );
  }

  async function createToken(): Promise<void> {
    const created = await app.run(() => api.createToken(newTokenName.trim()));
    if (created?.token) {
      createdToken = created.token;
      newTokenName = '';
      tokens = (await app.run(() => api.tokens())) ?? tokens;
    }
  }

  async function revoke(id: number): Promise<void> {
    await app.run(() => api.revokeToken(id), 'Token widerrufen');
    tokens = tokens.filter((t) => t.id !== id);
  }
</script>

<div class="settings">
  <section class="card">
    <h2>Bezeichnungen</h2>
    <div class="names">
      {#each app.channels as c (c.id)}
        <label class="field">
          <span>{c.id}</span>
          <div class="row">
            <input type="text" bind:value={names[c.id]} maxlength="60" />
            <button onclick={() => rename('channel', c.id)}>Speichern</button>
          </div>
        </label>
      {/each}
      {#each app.relays as r (r.id)}
        <label class="field">
          <span>{r.id}</span>
          <div class="row">
            <input type="text" bind:value={names[r.id]} maxlength="60" />
            <button onclick={() => rename('relay', r.id)}>Speichern</button>
          </div>
        </label>
      {/each}
    </div>
  </section>

  <section class="card">
    <h2>Netzwerk &amp; Uhrzeit</h2>
    {#if app.status}
      {@const n = app.status.network}
      {@const t = app.status.time}
      <dl>
        <dt>WLAN</dt>
        <dd>
          {#if n.wifi.connected}
            {n.wifi.ssid} · {n.wifi.signal} % · {n.wifi.ip ?? '–'}
          {:else if n.wifi.available}
            nicht verbunden
          {:else}
            kein Adapter erkannt
          {/if}
        </dd>
        <dt>Kabel</dt>
        <dd>{n.ethernet.connected ? `verbunden · ${n.ethernet.ip ?? '–'}` : 'nicht verbunden'}</dd>
        <dt>Uhrzeit</dt>
        <dd class:muted={!t.synchronized}>
          {t.source === 'ntp'
            ? 'per Internet abgeglichen'
            : t.source === 'rtc'
              ? 'Echtzeituhr (RTC), nicht abgeglichen'
              : 'nicht abgeglichen (keine RTC, kein Internet)'}
        </dd>
      </dl>
    {/if}
    <button class="primary" onclick={() => (app.wifiDialogOpen = true)}>WLAN einrichten</button>
  </section>

  <section class="card">
    <h2>Benachrichtigungen</h2>
    {#if system?.notifications === 'ntfy'}
      <p class="muted">Push über ntfy ist eingerichtet.</p>
    {:else}
      <p class="muted">
        Kein Push-Dienst konfiguriert (notify.ntfy in /etc/destillator/config.toml).
      </p>
    {/if}
    <button onclick={() => app.run(() => api.testNotification(), 'Testnachricht gesendet')}>
      Testbenachrichtigung senden
    </button>
  </section>

  <section class="card">
    <h2>Zugangs-Tokens</h2>
    <p class="muted">Für Handy-App und Browser. Das Token wird nur einmal angezeigt.</p>
    <ul>
      {#each tokens as t (t.id)}
        <li>
          <span>{t.name}</span>
          <span class="muted small">zuletzt {formatDateTime(t.last_used_at)}</span>
          <button class="danger" onclick={() => revoke(t.id)}>Widerrufen</button>
        </li>
      {/each}
    </ul>
    <div class="row">
      <input type="text" bind:value={newTokenName} placeholder="Bezeichnung, z.B. Handy" maxlength="60" />
      <button class="primary" disabled={!newTokenName.trim()} onclick={createToken}>Erzeugen</button>
    </div>
    {#if createdToken}
      <p class="token tabular">{createdToken}</p>
    {/if}
  </section>

  <section class="card">
    <h2>System</h2>
    {#if system}
      <dl>
        <dt>Version</dt>
        <dd>{system.version}</dd>
        <dt>Rechner</dt>
        <dd>{system.hostname}</dd>
        <dt>Laufzeit</dt>
        <dd>{formatDuration(system.uptime_s)}</dd>
        <dt>CPU-Temperatur</dt>
        <dd>{formatValue(system.cpu_temperature)} °C</dd>
        <dt>Hardware</dt>
        <dd>{system.hal_backend === 'mock' ? 'Simulation' : 'Echt'}</dd>
      </dl>
    {/if}
    <div class="row">
      <button onclick={refresh}>Aktualisieren</button>
      <button onclick={() => app.logout()}>Abmelden</button>
    </div>
  </section>
</div>

<style>
  .settings {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(320px, 1fr));
    gap: var(--gap);
    align-items: start;
  }

  section {
    display: grid;
    gap: 10px;
  }

  h2 {
    margin: 0;
    font-size: 1.1rem;
  }

  p {
    margin: 0;
  }

  .names {
    display: grid;
    gap: 10px;
  }

  .row {
    display: flex;
    gap: 8px;
  }

  ul {
    list-style: none;
    margin: 0;
    padding: 0;
    display: grid;
    gap: 6px;
  }

  li {
    display: flex;
    align-items: center;
    gap: 10px;
  }

  li span:first-child {
    flex: 1;
  }

  .small {
    font-size: 0.8rem;
  }

  .token {
    padding: 10px;
    border-radius: 10px;
    background: var(--surface-2);
    word-break: break-all;
    user-select: all;
  }

  dl {
    display: grid;
    grid-template-columns: auto 1fr;
    gap: 6px 16px;
    margin: 0;
  }

  dt {
    color: var(--text-dim);
  }

  dd {
    margin: 0;
  }
</style>
