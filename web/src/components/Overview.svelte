<script lang="ts">
  import { app } from '../lib/store.svelte';
  import AlarmList from './AlarmList.svelte';
  import ChannelTile from './ChannelTile.svelte';
  import RelayCard from './RelayCard.svelte';
</script>

<div class="overview">
  <section class="channels" aria-label="Messwerte">
    {#each app.channels as channel (channel.id)}
      <ChannelTile {channel} />
    {:else}
      <p class="muted">Keine Sensoren konfiguriert.</p>
    {/each}
  </section>

  <aside>
    <section aria-label="Relais" class="relays">
      {#each app.relays as relay (relay.id)}
        <RelayCard {relay} />
      {/each}
    </section>
    <AlarmList />
  </aside>
</div>

<style>
  .overview {
    display: grid;
    grid-template-columns: 1fr 300px;
    gap: var(--gap);
    align-items: start;
  }

  .channels {
    display: grid;
    grid-template-columns: repeat(auto-fill, minmax(200px, 1fr));
    gap: var(--gap);
  }

  aside {
    display: grid;
    gap: var(--gap);
  }

  .relays {
    display: grid;
    gap: var(--gap);
  }

  @media (max-width: 700px) {
    .overview {
      grid-template-columns: 1fr;
    }
    .channels {
      grid-template-columns: repeat(2, 1fr);
    }
  }
</style>
