<script lang="ts">
  // Bildschirmtastatur (QWERTZ) für das Touch-Display, z.B. zur Eingabe des WLAN-Passworts.
  let {
    value = $bindable(),
    onenter,
    enterLabel = 'OK',
  }: { value: string; onenter?: () => void; enterLabel?: string } = $props();

  type Layer = 'lower' | 'upper' | 'symbols';
  let layer = $state<Layer>('lower');
  let shiftOnce = $state(false);

  const letters = [
    ['1', '2', '3', '4', '5', '6', '7', '8', '9', '0', 'ß'],
    ['q', 'w', 'e', 'r', 't', 'z', 'u', 'i', 'o', 'p', 'ü'],
    ['a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', 'ö', 'ä'],
    ['y', 'x', 'c', 'v', 'b', 'n', 'm', '-', '_', '.', '@'],
  ];
  const symbols = [
    ['!', '"', '§', '$', '%', '&', '/', '(', ')', '=', '?'],
    ['+', '*', '#', "'", '<', '>', '|', '\\', '{', '}', '€'],
    ['[', ']', '^', '°', '~', '`', '´', ';', ':', ',', '²'],
    ['-', '_', '.', '@', 'µ', '³', '¤', '¡', '¿', '«', '»'],
  ];

  const rows = $derived(
    layer === 'symbols'
      ? symbols
      : layer === 'upper'
        ? letters.map((r) => r.map((k) => (k === 'ß' ? 'ẞ' : k.toUpperCase())))
        : letters,
  );

  function press(key: string): void {
    value += key;
    if (shiftOnce) {
      shiftOnce = false;
      layer = 'lower';
    }
  }

  function shift(): void {
    if (layer === 'lower') {
      layer = 'upper';
      shiftOnce = true;
    } else if (layer === 'upper' && shiftOnce) {
      shiftOnce = false; // zweimal tippen = Feststelltaste
    } else {
      layer = 'lower';
      shiftOnce = false;
    }
  }

  // Taste gedrückt halten → Löschen wiederholt sich
  let repeat: ReturnType<typeof setTimeout> | undefined;
  function backspaceStart(): void {
    value = value.slice(0, -1);
    let delay = 400;
    const tick = (): void => {
      value = value.slice(0, -1);
      delay = Math.max(60, delay * 0.8);
      repeat = setTimeout(tick, delay);
    };
    repeat = setTimeout(tick, delay);
  }
  function backspaceEnd(): void {
    clearTimeout(repeat);
  }
</script>

<div class="keyboard" role="group" aria-label="Bildschirmtastatur">
  {#each rows as row, r (r)}
    <div class="row">
      {#each row as key (key)}
        <button type="button" class="key" onpointerdown={(e) => e.preventDefault()} onclick={() => press(key)}>
          {key}
        </button>
      {/each}
    </div>
  {/each}
  <div class="row">
    <button
      type="button"
      class="key wide"
      class:active={layer === 'upper'}
      class:locked={layer === 'upper' && !shiftOnce}
      disabled={layer === 'symbols'}
      onclick={shift}
      aria-label="Umschalt">⇧</button
    >
    <button
      type="button"
      class="key wide"
      class:active={layer === 'symbols'}
      onclick={() => (layer = layer === 'symbols' ? 'lower' : 'symbols')}
      >{layer === 'symbols' ? 'abc' : '!#1'}</button
    >
    <button type="button" class="key space" onclick={() => press(' ')} aria-label="Leertaste"
      >␣</button
    >
    <button
      type="button"
      class="key wide"
      aria-label="Löschen"
      onpointerdown={backspaceStart}
      onpointerup={backspaceEnd}
      onpointerleave={backspaceEnd}
      onpointercancel={backspaceEnd}>⌫</button
    >
    <button type="button" class="key wide primary" onclick={() => onenter?.()}>{enterLabel}</button>
  </div>
</div>

<style>
  .keyboard {
    display: grid;
    gap: 6px;
    padding: 8px;
    border-radius: 12px;
    background: var(--surface-2);
    border: 1px solid var(--border);
  }

  .row {
    display: flex;
    gap: 6px;
  }

  .key {
    flex: 1;
    min-width: 0;
    min-height: 46px;
    padding: 0;
    font-size: 1.15rem;
    background: var(--surface);
  }

  .wide {
    flex: 1.6;
  }

  .space {
    flex: 4;
  }

  .key.primary {
    background: var(--accent);
    border-color: var(--accent);
    color: var(--accent-text);
    font-weight: 600;
    font-size: 1rem;
  }

  .active {
    border-color: var(--accent);
    color: var(--accent);
  }

  .locked {
    background: var(--accent);
    color: var(--accent-text);
  }
</style>
