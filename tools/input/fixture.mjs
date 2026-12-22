export const PAGE = String.raw`
<!doctype html>
<html><head><meta charset="utf-8"><style>
  html, body { margin: 0; padding: 0; background: #fff; }
  #wrap { position: relative; padding: 24px; }
  #field {
    font: 16px/1.4 sans-serif;
    padding: 4px 6px;
    border: 1px solid #888;
    width: 240px;
    box-sizing: border-box;
  }
  textarea#field { height: 72px; resize: none; }
  #mirror {
    position: absolute; left: 0; top: 0;
    font: 16px/1.4 sans-serif;
    padding: 0; border: 0; margin: 0;
    white-space: pre;
    visibility: hidden;
    pointer-events: none;
    overflow: hidden;
  }
</style></head>
<body><div id="wrap"><div id="mirror"></div></div>
<script>
const seg = new Intl.Segmenter('en', { granularity: 'grapheme' });
const mirror = document.getElementById('mirror');
let log = [];
let veto = new Set();

const boundaries = (s) => [...seg.segment(s)].map((x) => x.index);
const field = () => window.__parityField;

function graphemeIndex(codeUnit) {
  const value = field().value;
  const bounds = boundaries(value);
  if (codeUnit >= value.length) { return bounds.length; }
  const exact = bounds.indexOf(codeUnit);
  if (exact >= 0) { return exact; }
  let best = 0;
  for (let i = 0; i < bounds.length; i++) { if (bounds[i] <= codeUnit) { best = i; } }
  return best;
}

function codeUnitIndex(index) {
  const bounds = boundaries(field().value);
  return index >= bounds.length ? field().value.length : bounds[index];
}

document.addEventListener('beforeinput', (e) => {
  log.push('beforeinput:' + e.inputType + (e.cancelable ? '' : '~'));
  if (veto.has(e.inputType) || veto.has('*')) { e.preventDefault(); }
}, true);

document.addEventListener('input', (e) => { log.push('input:' + e.inputType); }, true);

window.__parity = {
  setup(cfg) {
    log = [];
    veto = new Set();

    const tag = cfg.tag === 'textarea' ? 'textarea' : 'input';
    const el = document.createElement(tag);
    el.id = 'field';
    if (tag === 'input') { el.type = cfg.type || 'text'; }
    for (const name of ['maxlength', 'readonly', 'disabled', 'placeholder']) {
      if (cfg[name] === undefined) { el.removeAttribute(name); }
      else { el.setAttribute(name, cfg[name] === true ? '' : String(cfg[name])); }
    }
    el.value = cfg.value ?? '';

    const old = field();
    if (old) { old.replaceWith(el); } else { document.getElementById('wrap').appendChild(el); }
    window.__parityField = el;

    if (cfg.caret !== undefined) { el.setSelectionRange(cfg.caret, cfg.caret); }
    el.blur();
    return { ok: true };
  },

  caretPoint(index) {
    const el = field();
    const style = getComputedStyle(el);
    const width = el.clientWidth - parseFloat(style.paddingLeft) - parseFloat(style.paddingRight);

    mirror.style.width = width + 'px';
    mirror.style.whiteSpace = el.tagName === 'TEXTAREA' ? 'pre-wrap' : 'pre';
    mirror.textContent = el.value.slice(0, codeUnitIndex(index));

    const marker = document.createElement('span');
    marker.textContent = '\u200b';
    mirror.appendChild(marker);

    const outer = el.getBoundingClientRect();
    const inner = mirror.getBoundingClientRect();
    const rect = marker.getBoundingClientRect();

    const originX = outer.left + parseFloat(style.borderLeftWidth) + parseFloat(style.paddingLeft) - el.scrollLeft;
    const originY = outer.top + parseFloat(style.borderTopWidth) + parseFloat(style.paddingTop) - el.scrollTop;

    return {
      x: originX + (rect.left - inner.left),
      y: originY + (rect.top - inner.top) + rect.height / 2,
    };
  },

  fieldRect() {
    const r = field().getBoundingClientRect();
    return { x: r.left, y: r.top, w: r.width, h: r.height };
  },

  note(text) { log.push('clip:' + text); },

  setVeto(list) { veto = new Set(list); },

  state() {
    const el = field();
    const hasSelection = typeof el.selectionStart === 'number';
    return {
      value: el.value,
      selStart: hasSelection ? graphemeIndex(el.selectionStart) : 0,
      selEnd: hasSelection ? graphemeIndex(el.selectionEnd) : 0,
      dir: hasSelection ? el.selectionDirection || 'none' : 'none',
      focused: document.activeElement === el,
      events: log.splice(0, log.length),
    };
  },
};
</script></body></html>
`;
