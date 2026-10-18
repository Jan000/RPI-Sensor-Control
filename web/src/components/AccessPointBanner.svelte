<script lang="ts">
  // Hinweis am Display, solange der Einrichtungs-Hotspot läuft: Zugangsdaten + QR-Codes.
  import { api, type AccessPoint } from '../lib/api';
  import { app } from '../lib/store.svelte';
  import QrCode from './QrCode.svelte';

  let ap = $state<AccessPoint | null>(null);

  $effect(() => {
    if (app.status?.ap.active) {
      void api
        .accessPoint()
        .then((a) => (ap = a))
        .catch(() => (ap = null));
    }
  });

  // WLAN-QR-Code nach dem üblichen Schema (Sonderzeichen maskieren)
  const escape = (v: string): string => v.replace(/([\\;,:"])/g, '\\$1');
  const wifiQr = $derived(ap ? `WIFI:T:WPA;S:${escape(ap.ssid)};P:${escape(ap.password)};;` : '');
  const url = $derived(ap ? `http://${ap.address}` : '');
</script>

{#if app.status?.ap.active && ap}
  <section class="card banner" aria-label="Einrichtungs-WLAN aktiv">
    <div class="text">
      <h2>Kein WLAN – Einrichtung per Handy</h2>
      <ol>
        <li>
          Mit dem Handy das WLAN <strong>{ap.ssid}</strong> verbinden<br />
          Passwort: <strong class="tabular">{ap.password}</strong>
        </li>
        <li>Die Einrichtungsseite öffnet sich (sonst <strong>{url}</strong> aufrufen)</li>
        <li>Heim-WLAN auswählen und Passwort eingeben</li>
      </ol>
      <div class="buttons">
        <button onclick={() => (app.wifiDialogOpen = true)}>Hier am Display einrichten</button>
        <button
          class="ghost"
          onclick={() =>
            app.run(() => api.setAccessPoint(false), 'Einrichtungs-WLAN beendet').then(() =>
              app.refreshStatus(),
            )}>Hotspot beenden</button
        >
      </div>
    </div>
    <figure>
      <QrCode size={150} text={wifiQr} label="QR-Code: mit dem Einrichtungs-WLAN verbinden" />
      <figcaption>1. WLAN</figcaption>
    </figure>
    <figure>
      <QrCode size={150} text={url} label="QR-Code: Einrichtungsseite öffnen" />
      <figcaption>2. Seite</figcaption>
    </figure>
  </section>
{/if}

<style>
  .banner {
    display: flex;
    gap: 16px;
    align-items: center;
    border-color: var(--accent);
    margin-bottom: var(--gap);
  }

  .text {
    flex: 1;
    min-width: 0;
  }

  h2 {
    margin: 0 0 6px;
    font-size: 1.15rem;
    color: var(--accent);
  }

  ol {
    margin: 0 0 10px;
    padding-left: 20px;
    display: grid;
    gap: 4px;
  }

  .buttons {
    display: flex;
    gap: 8px;
    flex-wrap: wrap;
  }

  figure {
    margin: 0;
    display: grid;
    justify-items: center;
    gap: 4px;
  }

  figcaption {
    font-size: 0.8rem;
    color: var(--text-dim);
  }

  @media (max-width: 700px) {
    .banner {
      flex-wrap: wrap;
    }
  }
</style>
