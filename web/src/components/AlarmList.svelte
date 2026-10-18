<script lang="ts">
  import { api } from '../lib/api';
  import { formatTime, severityLabel } from '../lib/format';
  import { app } from '../lib/store.svelte';
</script>

<section class="card alarms" aria-label="Aktive Warnungen">
  <h2>Warnungen</h2>
  {#each app.alarms as alarm (alarm.id)}
    <div class="alarm {alarm.severity}" class:acked={alarm.acked_at !== null}>
      <div class="text">
        <span class="badge {alarm.severity}">{severityLabel[alarm.severity]}</span>
        <span class="muted tabular">{formatTime(alarm.raised_at)}</span>
        <p>{alarm.message}</p>
      </div>
      {#if alarm.acked_at === null}
        <button onclick={() => app.run(() => api.ackAlarm(alarm.id))}>Quittieren</button>
      {/if}
    </div>
  {:else}
    <p class="muted">Keine aktiven Warnungen.</p>
  {/each}
</section>

<style>
  .alarms {
    display: grid;
    gap: 10px;
  }

  h2 {
    margin: 0;
    font-size: 1rem;
  }

  p {
    margin: 4px 0 0;
  }

  .alarm {
    display: grid;
    grid-template-columns: 1fr auto;
    align-items: center;
    gap: 8px;
    padding: 10px;
    border-radius: 10px;
    border-left: 4px solid var(--warn);
    background: var(--surface-2);
  }

  .alarm.critical {
    border-left-color: var(--crit);
  }

  .alarm.info {
    border-left-color: var(--info);
  }

  .alarm.acked {
    opacity: 0.7;
  }

  .text {
    font-size: 0.9rem;
  }
</style>
