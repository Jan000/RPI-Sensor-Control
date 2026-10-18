<script lang="ts">
  import { app } from '../lib/store.svelte';

  let token = $state('');
</script>

<div class="login">
  <form
    class="card"
    onsubmit={(e) => {
      e.preventDefault();
      app.login(token);
    }}
  >
    <h1>Destillator</h1>
    <p class="muted">
      Bitte ein Zugangs-Token eingeben. Erzeugen am Display unter „System“ oder auf dem Pi mit
      <code>destillator token create Handy</code>.
    </p>
    <input type="password" bind:value={token} placeholder="Zugangs-Token" autocomplete="current-password" />
    <button class="primary" type="submit" disabled={!token.trim()}>Anmelden</button>
  </form>
</div>

<style>
  .login {
    display: grid;
    place-items: center;
    min-height: 100dvh;
    padding: 16px;
  }

  form {
    display: grid;
    gap: 14px;
    width: min(420px, 100%);
  }

  h1 {
    margin: 0;
    color: var(--accent);
  }

  p {
    margin: 0;
  }
</style>
