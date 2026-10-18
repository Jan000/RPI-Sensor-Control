<script lang="ts">
  import AccessPointBanner from './components/AccessPointBanner.svelte';
  import History from './components/History.svelte';
  import Login from './components/Login.svelte';
  import Overview from './components/Overview.svelte';
  import Rules from './components/Rules.svelte';
  import Settings from './components/Settings.svelte';
  import TopBar from './components/TopBar.svelte';
  import WifiDialog from './components/WifiDialog.svelte';
  import { app } from './lib/store.svelte';
</script>

{#if app.needsLogin}
  <Login />
{:else}
  <div class="layout">
    <TopBar />
    <main>
      <AccessPointBanner />
      {#if app.view === 'overview'}
        <Overview />
      {:else if app.view === 'history'}
        <History />
      {:else if app.view === 'rules'}
        <Rules />
      {:else}
        <Settings />
      {/if}
    </main>
  </div>
{/if}

{#if app.wifiDialogOpen && !app.needsLogin}
  <WifiDialog />
{/if}

{#if app.toast}
  <div class="toast" class:error={app.toast.error} role="status">{app.toast.text}</div>
{/if}

<style>
  .layout {
    display: grid;
    grid-template-rows: auto 1fr;
    height: 100dvh;
  }

  main {
    overflow-y: auto;
    padding: var(--gap);
    padding-bottom: calc(var(--gap) + env(safe-area-inset-bottom));
  }

  .toast {
    position: fixed;
    left: 50%;
    bottom: 20px;
    transform: translateX(-50%);
    max-width: calc(100vw - 32px);
    padding: 12px 20px;
    border-radius: 12px;
    background: var(--surface-2);
    border: 1px solid var(--border);
    box-shadow: 0 6px 24px rgb(0 0 0 / 0.35);
    z-index: 100;
  }

  .toast.error {
    border-color: var(--crit);
    color: var(--crit);
  }
</style>
