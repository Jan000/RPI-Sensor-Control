<script lang="ts">
  import { api, type Rule } from '../lib/api';
  import { formatValue, severityLabel } from '../lib/format';
  import { app } from '../lib/store.svelte';
  import RuleEditor from './RuleEditor.svelte';

  let editing = $state<Rule | null>(null);

  const stateLabel: Record<NonNullable<Rule['state']>, string> = {
    disabled: 'Aus',
    inactive: 'Bereit',
    pending: 'Verzögerung',
    active: 'Aktiv',
    fault: 'Sensorstörung',
  };

  function newRule(): Rule {
    const first = app.channels[0];
    return {
      id: '',
      name: '',
      enabled: true,
      channel_id: first?.id ?? '',
      comparison: 'above',
      threshold: first?.value !== null && first?.value !== undefined ? Math.round(first.value) : 50,
      hysteresis: 1,
      delay_s: 0,
      relay_actions: [],
      notify: { severity: 'warning', notify_on_clear: true },
    };
  }

  function describe(rule: Rule): string {
    const c = app.channel(rule.channel_id);
    const unit = c?.unit ?? '';
    const parts: string[] = [];
    for (const a of rule.relay_actions) {
      parts.push(`${app.relay(a.relay_id)?.name ?? a.relay_id} ${a.on ? 'EIN' : 'AUS'}`);
    }
    if (rule.notify) parts.push(`${severityLabel[rule.notify.severity]} senden`);
    return `${c?.name ?? rule.channel_id} ${rule.comparison === 'above' ? 'über' : 'unter'} ${formatValue(rule.threshold)} ${unit} → ${parts.join(', ')}`;
  }

  async function toggleEnabled(rule: Rule): Promise<void> {
    const updated = await app.run(() => api.updateRule({ ...rule, enabled: !rule.enabled }));
    if (updated) app.upsertRule(updated);
  }
</script>

<div class="rules">
  <div class="toolbar">
    <h1>Regeln &amp; Warnungen</h1>
    <button class="primary" onclick={() => (editing = newRule())}>+ Neue Regel</button>
  </div>

  {#each app.rules as rule (rule.id)}
    <article class="card rule" class:disabled={!rule.enabled}>
      <div class="info">
        <div class="title">
          <h2>{rule.name}</h2>
          <span class="badge {rule.state ?? ''}">{stateLabel[rule.state ?? 'inactive']}</span>
        </div>
        <p class="muted">{describe(rule)}</p>
        <p class="muted small">
          Hysterese {formatValue(rule.hysteresis)}
          {#if rule.delay_s > 0}· Verzögerung {rule.delay_s} s{/if}
        </p>
      </div>
      <div class="actions">
        <button onclick={() => toggleEnabled(rule)}>{rule.enabled ? 'Deaktivieren' : 'Aktivieren'}</button>
        <button onclick={() => (editing = structuredClone($state.snapshot(rule)))}>Bearbeiten</button>
      </div>
    </article>
  {:else}
    <div class="card empty">
      <p>Noch keine Regeln.</p>
      <p class="muted">
        Regeln überwachen einen Messwert und schalten bei Über- oder Unterschreitung Relais
        und/oder senden eine Warnung aufs Handy.
      </p>
    </div>
  {/each}
</div>

{#if editing}
  <RuleEditor rule={editing} onclose={() => (editing = null)} />
{/if}

<style>
  .rules {
    display: grid;
    gap: var(--gap);
  }

  .toolbar {
    display: flex;
    justify-content: space-between;
    align-items: center;
    gap: var(--gap);
  }

  h1 {
    margin: 0;
    font-size: 1.3rem;
  }

  h2 {
    margin: 0;
    font-size: 1.05rem;
  }

  p {
    margin: 4px 0 0;
  }

  .small {
    font-size: 0.85rem;
  }

  .rule {
    display: flex;
    justify-content: space-between;
    align-items: center;
    gap: var(--gap);
  }

  .rule.disabled {
    opacity: 0.6;
  }

  .title {
    display: flex;
    align-items: center;
    gap: 10px;
  }

  .actions {
    display: flex;
    gap: 8px;
    flex-shrink: 0;
  }

  @media (max-width: 700px) {
    .rule {
      flex-direction: column;
      align-items: stretch;
    }
    .actions button {
      flex: 1;
    }
  }
</style>
