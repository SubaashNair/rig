<svg xmlns="http://www.w3.org/2000/svg" width="512" height="512" viewBox="0 0 512 512">
  <title>Rig</title>
  <desc>A processor chip seen from the front: a dark package with pins along every side, a bright die with a pulse running across it and a dot marking the first pin, each piece with a hard shadow.</desc>
  <defs>
    <linearGradient id="main" x1="0" y1="0" x2="1" y2="1">
      <stop stop-color="{{ icon_main }}"/>
      <stop offset="1" stop-color="{{ icon_main_end }}"/>
    </linearGradient>
    <g id="pins">
      <rect x="172" y="92" width="24" height="60" rx="8"/>
      <rect x="220" y="92" width="24" height="60" rx="8"/>
      <rect x="268" y="92" width="24" height="60" rx="8"/>
      <rect x="316" y="92" width="24" height="60" rx="8"/>
      <rect x="172" y="360" width="24" height="60" rx="8"/>
      <rect x="220" y="360" width="24" height="60" rx="8"/>
      <rect x="268" y="360" width="24" height="60" rx="8"/>
      <rect x="316" y="360" width="24" height="60" rx="8"/>
      <rect x="92" y="172" width="60" height="24" rx="8"/>
      <rect x="92" y="220" width="60" height="24" rx="8"/>
      <rect x="92" y="268" width="60" height="24" rx="8"/>
      <rect x="92" y="316" width="60" height="24" rx="8"/>
      <rect x="360" y="172" width="60" height="24" rx="8"/>
      <rect x="360" y="220" width="60" height="24" rx="8"/>
      <rect x="360" y="268" width="60" height="24" rx="8"/>
      <rect x="360" y="316" width="60" height="24" rx="8"/>
    </g>
  </defs>
  <g transform="translate(256 256) scale(1.2) translate(-256 -256)">
    <!-- The pins and the package; one hard shadow, as Hype's slides. -->
    <use href="#pins" fill="{{ icon_shadow }}" transform="translate(0 8)"/>
    <rect x="136" y="136" width="240" height="240" rx="26" fill="{{ icon_shadow }}" transform="translate(0 8)"/>
    <use href="#pins" fill="{{ icon_edge }}"/>
    <rect x="136" y="136" width="240" height="240" rx="26" fill="{{ icon_body }}" stroke="{{ icon_edge }}" stroke-width="3"/>
    <!-- The die, with the pulse of what the machine is doing across it. -->
    <rect x="172" y="172" width="168" height="168" rx="16" fill="url(#main)"/>
    <path d="M192 260H220L236 222L260 300L278 244L290 260H320" fill="none" stroke="{{ icon_shadow }}" stroke-width="14" stroke-linecap="round" stroke-linejoin="round"/>
    <!-- The first pin, marked as chips mark it. -->
    <circle cx="154" cy="154" r="8" fill="{{ icon_mark }}"/>
  </g>
</svg>
