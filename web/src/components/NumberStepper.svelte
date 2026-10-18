<script lang="ts">
  // Zahleneingabe mit großen −/+ Tasten (Touch, ohne Bildschirmtastatur bedienbar).
  let {
    value = $bindable(),
    step = 1,
    min = -Infinity,
    max = Infinity,
    unit = '',
    label,
  }: {
    value: number;
    step?: number;
    min?: number;
    max?: number;
    unit?: string;
    label: string;
  } = $props();

  const decimals = $derived(step < 1 ? 1 : 0);
  let repeat: ReturnType<typeof setTimeout> | undefined;

  function change(direction: 1 | -1): void {
    const next = Math.round((value + direction * step) / step) * step;
    value = Math.min(max, Math.max(min, Number(next.toFixed(decimals))));
  }

  // Gedrückt halten → schneller Durchlauf
  function press(direction: 1 | -1): void {
    change(direction);
    let delay = 400;
    const tick = (): void => {
      change(direction);
      delay = Math.max(60, delay * 0.8);
      repeat = setTimeout(tick, delay);
    };
    repeat = setTimeout(tick, delay);
  }

  function release(): void {
    clearTimeout(repeat);
  }
</script>

<div class="field">
  <span class="label">{label}</span>
  <div class="stepper">
    <button
      type="button"
      aria-label="{label} verringern"
      onpointerdown={() => press(-1)}
      onpointerup={release}
      onpointerleave={release}
      onpointercancel={release}>−</button
    >
    <label class="value">
      <input
        type="number"
        inputmode="decimal"
        {step}
        {min}
        {max}
        bind:value
        aria-label={label}
        class="tabular"
      />
      <span class="unit">{unit}</span>
    </label>
    <button
      type="button"
      aria-label="{label} erhöhen"
      onpointerdown={() => press(1)}
      onpointerup={release}
      onpointerleave={release}
      onpointercancel={release}>+</button
    >
  </div>
</div>

<style>
  .field {
    display: grid;
    gap: 6px;
    align-content: start;
  }

  .label {
    color: var(--text-dim);
    font-size: 0.9rem;
  }

  .stepper {
    display: grid;
    grid-template-columns: var(--touch) 1fr var(--touch);
    gap: 6px;
  }

  .stepper button {
    padding: 0;
    font-size: 1.6rem;
    font-weight: 700;
  }

  .value {
    position: relative;
  }

  input {
    text-align: center;
    font-size: 1.2rem;
    font-weight: 600;
    padding-right: 40px !important;
    -moz-appearance: textfield;
    appearance: textfield;
  }

  input::-webkit-inner-spin-button,
  input::-webkit-outer-spin-button {
    -webkit-appearance: none;
    margin: 0;
  }

  .unit {
    position: absolute;
    right: 12px;
    top: 50%;
    transform: translateY(-50%);
    color: var(--text-dim);
  }
</style>
