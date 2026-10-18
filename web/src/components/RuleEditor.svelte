<script lang="ts">
  import { untrack } from 'svelte';

  import { api, type Rule, type Severity } from '../lib/api';
  import { severityLabel } from '../lib/format';
  import { app } from '../lib/store.svelte';
  import NumberStepper from './NumberStepper.svelte';

  let { rule, onclose }: { rule: Rule; onclose: () => void } = $props();

  // Lokale, editierbare Kopie; der Dialog wird je Regel neu erzeugt.
  let draft = $state(untrack(() => structuredClone($state.snapshot(rule))));
  let saving = $state(false);
  const isNew = $derived(!rule.id);
  const unit = $derived(app.channel(draft.channel_id)?.unit ?? '');

  type RelayChoice = 'none' | 'on' | 'off';
  function relayChoice(relayId: string): RelayChoice {
    const a = draft.relay_actions.find((x) => x.relay_id === relayId);
    return a ? (a.on ? 'on' : 'off') : 'none';
  }

  function setRelayChoice(relayId: string, choice: RelayChoice): void {
    const others = draft.relay_actions.filter((x) => x.relay_id !== relayId);
    draft.relay_actions =
      choice === 'none'
        ? others
        : [...others, { relay_id: relayId, on: choice === 'on', revert_on_clear: true }];
  }

  function setNotify(severity: Severity | 'none'): void {
    draft.notify =
      severity === 'none'
        ? null
        : { severity, notify_on_clear: draft.notify?.notify_on_clear ?? true };
  }

  const valid = $derived(
    draft.name.trim().length > 0 &&
      draft.channel_id !== '' &&
      (draft.relay_actions.length > 0 || draft.notify !== null),
  );

  async function save(): Promise<void> {
    saving = true;
    const body = { ...draft, name: draft.name.trim() };
    const saved = await app.run(
      () => (isNew ? api.createRule(body) : api.updateRule(body)),
      'Regel gespeichert',
    );
    saving = false;
    if (saved) {
      app.upsertRule(saved);
      onclose();
    }
  }

  async function remove(): Promise<void> {
    if (!confirmDelete) {
      confirmDelete = true;
      return;
    }
    const ok = await app.run(() => api.deleteRule(rule.id), 'Regel gelöscht');
    if (ok !== undefined) {
      app.rules = app.rules.filter((r) => r.id !== rule.id);
      onclose();
    }
  }
  let confirmDelete = $state(false);
</script>

<div class="backdrop" role="presentation" onclick={onclose}></div>
<div class="dialog card" role="dialog" aria-modal="true" aria-label="Regel bearbeiten">
  <h2>{isNew ? 'Neue Regel' : 'Regel bearbeiten'}</h2>

  <div class="grid">
    <label class="field wide">
      Name
      <input type="text" bind:value={draft.name} maxlength="80" placeholder="z.B. Kühlwasser an" />
    </label>

    <label class="field">
      Messwert
      <select bind:value={draft.channel_id}>
        {#each app.channels as c (c.id)}
          <option value={c.id}>{c.name} ({c.unit})</option>
        {/each}
      </select>
    </label>

    <div class="field">
      <span>Bedingung</span>
      <div class="segmented">
        <button
          type="button"
          class:selected={draft.comparison === 'above'}
          onclick={() => (draft.comparison = 'above')}>Überschreitet</button
        >
        <button
          type="button"
          class:selected={draft.comparison === 'below'}
          onclick={() => (draft.comparison = 'below')}>Unterschreitet</button
        >
      </div>
    </div>

    <NumberStepper label="Schwelle" bind:value={draft.threshold} step={0.5} {unit} />
    <NumberStepper label="Hysterese" bind:value={draft.hysteresis} step={0.1} min={0} {unit} />
    <NumberStepper label="Verzögerung" bind:value={draft.delay_s} step={5} min={0} max={86400} unit="s" />

    <div class="field">
      <span>Warnung aufs Handy</span>
      <select
        value={draft.notify?.severity ?? 'none'}
        onchange={(e) => setNotify(e.currentTarget.value as Severity | 'none')}
      >
        <option value="none">Keine</option>
        {#each Object.entries(severityLabel) as [value, label] (value)}
          <option {value}>{label}</option>
        {/each}
      </select>
      {#if draft.notify}
        <label class="check">
          <input type="checkbox" bind:checked={draft.notify.notify_on_clear} />
          Entwarnung senden
        </label>
      {/if}
    </div>

    {#each app.relays as relay (relay.id)}
      <div class="field">
        <span>{relay.name}</span>
        <div class="segmented">
          {#each [['none', 'Nicht'], ['on', 'EIN'], ['off', 'AUS']] as [value, label] (value)}
            <button
              type="button"
              class:selected={relayChoice(relay.id) === value}
              onclick={() => setRelayChoice(relay.id, value as RelayChoice)}>{label}</button
            >
          {/each}
        </div>
      </div>
    {/each}
  </div>

  <p class="hint muted">
    Relais werden beim Aufheben der Regel zurückgeschaltet. Aufgehoben wird, wenn der Wert die
    Schwelle um die Hysterese zurück kreuzt. Bei Sensorstörung gehen die Relais in den sicheren
    Zustand.
  </p>

  <div class="buttons">
    {#if !isNew}
      <button class="danger" onclick={remove}>{confirmDelete ? 'Wirklich löschen?' : 'Löschen'}</button>
    {/if}
    <label class="check enabled">
      <input type="checkbox" bind:checked={draft.enabled} /> Aktiv
    </label>
    <button onclick={onclose}>Abbrechen</button>
    <button class="primary" disabled={!valid || saving} onclick={save}>Speichern</button>
  </div>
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
    inset: 12px;
    max-width: 900px;
    margin: 0 auto;
    overflow-y: auto;
    z-index: 61;
    display: grid;
    gap: var(--gap);
    align-content: start;
  }

  h2 {
    margin: 0;
  }

  .grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(260px, 1fr));
    gap: var(--gap);
  }

  .field {
    display: grid;
    gap: 6px;
    color: var(--text-dim);
    font-size: 0.9rem;
    align-content: start;
  }

  .wide {
    grid-column: 1 / -1;
  }

  .check {
    display: flex;
    align-items: center;
    gap: 10px;
    min-height: 44px;
    color: var(--text);
  }

  .check input {
    width: 24px;
    height: 24px;
  }

  .hint {
    margin: 0;
    font-size: 0.85rem;
  }

  .buttons {
    display: flex;
    gap: 8px;
    align-items: center;
    flex-wrap: wrap;
  }

  .enabled {
    margin-left: auto;
  }
</style>
