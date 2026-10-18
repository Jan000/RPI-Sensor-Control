<script lang="ts">
  import qrcode from 'qrcode-generator';

  // QR-Code als SVG (ein Pfad, skaliert verlustfrei).
  let { text, size = 180, label }: { text: string; size?: number; label: string } = $props();

  const code = $derived.by(() => {
    const qr = qrcode(0, 'M');
    qr.addData(text);
    qr.make();
    const n = qr.getModuleCount();
    let d = '';
    for (let row = 0; row < n; row++) {
      for (let col = 0; col < n; col++) {
        if (qr.isDark(row, col)) d += `M${col} ${row}h1v1h-1z`;
      }
    }
    return { n, d };
  });
</script>

<svg
  width={size}
  height={size}
  viewBox="-2 -2 {code.n + 4} {code.n + 4}"
  role="img"
  aria-label={label}
  shape-rendering="crispEdges"
>
  <rect x="-2" y="-2" width={code.n + 4} height={code.n + 4} fill="#fff" />
  <path d={code.d} fill="#000" />
</svg>
