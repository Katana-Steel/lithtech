// Input from the page to the engine Worker. A blocked Worker gets no messages, so the page writes into
// a SharedArrayBuffer and the engine drains it once per frame (web/engine/web_input.cpp).
//
// Layout (Int32Array):
//   [0] events written, [1] events read
//   [2] dx, [3] dy, [4] wheel notches: summed by the page, taken (set to 0) by the Worker
//   [5] x, [6] y: last absolute position, 0..65535 of the canvas
//   [7] events lost because the ring was full
//   [HEADER..] ring of CAPACITY events, 4 ints each: type, a, b, c

export const EVENT = { keyDown: 1, keyUp: 2, text: 3, buttonDown: 4, buttonUp: 5, releaseAll: 6, keyCap: 7 };
const HEADER = 16;
const CAPACITY = 512;
const POSITION_SCALE = 65536;

export function createInputBuffer() {
  return new SharedArrayBuffer((HEADER + CAPACITY * 4) * 4);
}

// KeyboardEvent.code -> SDL scancode (USB HID usage).
const SCANCODES = (() => {
  const map = {};
  for (let i = 0; i < 26; i++) map[`Key${String.fromCharCode(65 + i)}`] = 4 + i;
  for (let i = 1; i <= 9; i++) map[`Digit${i}`] = 29 + i;
  map.Digit0 = 39;
  for (let i = 1; i <= 12; i++) map[`F${i}`] = 57 + i;
  for (let i = 1; i <= 9; i++) map[`Numpad${i}`] = 88 + i;
  Object.assign(map, {
    Enter: 40, Escape: 41, Backspace: 42, Tab: 43, Space: 44, Minus: 45, Equal: 46, BracketLeft: 47,
    BracketRight: 48, Backslash: 49, Semicolon: 51, Quote: 52, Backquote: 53, Comma: 54, Period: 55,
    Slash: 56, CapsLock: 57, PrintScreen: 70, ScrollLock: 71, Pause: 72, Insert: 73, Home: 74,
    PageUp: 75, Delete: 76, End: 77, PageDown: 78, ArrowRight: 79, ArrowLeft: 80, ArrowDown: 81,
    ArrowUp: 82, NumLock: 83, NumpadDivide: 84, NumpadMultiply: 85, NumpadSubtract: 86, NumpadAdd: 87,
    NumpadEnter: 88, Numpad0: 98, NumpadDecimal: 99, IntlBackslash: 100, ContextMenu: 101,
    ControlLeft: 224, ShiftLeft: 225, AltLeft: 226, MetaLeft: 227, ControlRight: 228, ShiftRight: 229,
    AltRight: 230, MetaRight: 231,
  });
  return map;
})();

const LAYOUT_CODES = /^(Key[A-Z]|Minus|Equal|BracketLeft|BracketRight|Backslash|Semicolon|Quote|Backquote|Comma|Period|Slash|IntlBackslash)$/;

// Page side.
export class InputWriter {
  constructor(sab) {
    this.i32 = new Int32Array(sab);
    this.caps = new Map();
  }

  push(type, a = 0, b = 0, c = 0) {
    const { i32 } = this;
    const written = Atomics.load(i32, 0);
    if (written - Atomics.load(i32, 1) >= CAPACITY) {
      Atomics.add(i32, 7, 1);
      return;
    }
    const at = HEADER + (written % CAPACITY) * 4;
    i32[at] = type;
    i32[at + 1] = a;
    i32[at + 2] = b;
    i32[at + 3] = c;
    Atomics.store(i32, 0, written + 1);
  }

  move(dx, dy) {
    Atomics.add(this.i32, 2, dx);
    Atomics.add(this.i32, 3, dy);
  }

  wheel(notches) {
    Atomics.add(this.i32, 4, notches);
  }

  position(fx, fy) {
    const clamp = (f) => Math.max(0, Math.min(POSITION_SCALE - 1, Math.round(f * POSITION_SCALE)));
    Atomics.store(this.i32, 5, clamp(fx));
    Atomics.store(this.i32, 6, clamp(fy));
  }

  key(code, down) {
    const sc = SCANCODES[code];
    if (sc) this.push(down ? EVENT.keyDown : EVENT.keyUp, sc);
    return !!sc;
  }

  text(codePoint) {
    this.push(EVENT.text, codePoint);
  }

  // The character of a key position on the player's layout, for the key names of the controls screen.
  // Only the letter and punctuation keys change with the layout. The digit row stays digits, as SDL shows
  // it on AZERTY, and the numpad keeps its names ("Numpad +").
  keyCap(code, char) {
    const sc = SCANCODES[code];
    if (!sc || !LAYOUT_CODES.test(code) || [...char].length !== 1 || char === ' ') return false;
    const cp = char.toLowerCase().codePointAt(0);
    if (this.caps.get(sc) === cp) return false;
    this.caps.set(sc, cp);
    this.push(EVENT.keyCap, sc, cp);
    return true;
  }

  button(domButton, down) {
    // DOM 0 left, 1 middle, 2 right -> SDL 1, 2, 3.
    this.push(down ? EVENT.buttonDown : EVENT.buttonUp, domButton + 1, Atomics.load(this.i32, 5), Atomics.load(this.i32, 6));
  }

  releaseAll() {
    this.push(EVENT.releaseAll);
  }
}

// Worker side. Called by web_input_take with pointers into the wasm heap.
export function makeInputReader(sab) {
  const i32 = new Int32Array(sab);
  return (HEAP32, eventsPtr, maxEvents, motionPtr) => {
    const read = Atomics.load(i32, 1);
    const n = Math.min(Atomics.load(i32, 0) - read, maxEvents);
    for (let k = 0; k < n; k++) {
      const at = HEADER + ((read + k) % CAPACITY) * 4;
      HEAP32.set(i32.subarray(at, at + 4), (eventsPtr >> 2) + k * 4);
    }
    Atomics.store(i32, 1, read + n);
    const m = motionPtr >> 2;
    HEAP32[m] = Atomics.exchange(i32, 2, 0);
    HEAP32[m + 1] = Atomics.exchange(i32, 3, 0);
    HEAP32[m + 2] = Atomics.exchange(i32, 4, 0);
    HEAP32[m + 3] = Atomics.load(i32, 5);
    HEAP32[m + 4] = Atomics.load(i32, 6);
    HEAP32[m + 5] = Atomics.exchange(i32, 7, 0);
    return n;
  };
}

// Chrome and Edge give the whole layout at once. Other browsers learn each key when it is first pressed.
async function learnLayout(writer, log) {
  if (!navigator.keyboard?.getLayoutMap) {
    log('input: no keyboard layout map in this browser; the key names follow each key at its first press');
    return;
  }
  try {
    const map = await navigator.keyboard.getLayoutMap();
    let sent = 0;
    for (const [code, key] of map) if (writer.keyCap(code, key)) sent++;
    log(`input: keyboard layout map: ${map.size} keys, ${sent} sent to the engine`);
  } catch (e) {
    log(`input: keyboard layout map refused (${e.name}: ${e.message}); the key names follow each key at its first press`);
  }
}

// Connects the page events to the ring. The engine asks for pointer lock in play and frees it in menus.
// While it wants the lock but does not have it (Escape, focus loss), the overlay asks for a click.
// rawMouse: ask for unadjustedMovement (no OS acceleration). macOS synthetic events carry no raw motion.
export function attachInput({ canvas, overlay, writer, log, rawMouse = true }) {
  learnLayout(writer, log);
  let wantsLock = false;
  let started = false;
  const locked = () => document.pointerLockElement === canvas;

  const update = () => {
    overlay.hidden = !(started && wantsLock && !locked());
  };

  const requestLock = async () => {
    if (!rawMouse) {
      try {
        await canvas.requestPointerLock();
      } catch (e) {
        log(`input: pointer lock refused (${e.name}: ${e.message})`);
      }
      return;
    }
    try {
      await canvas.requestPointerLock({ unadjustedMovement: true });
    } catch (e) {
      log(`input: pointer lock with unadjustedMovement refused (${e.name}), trying without it`);
      try {
        await canvas.requestPointerLock();
      } catch (e2) {
        log(`input: pointer lock refused (${e2.name}: ${e2.message})`);
      }
    }
  };

  // Keys reach the game while the canvas has focus or the pointer is locked.
  const active = () => started && (locked() || document.activeElement === canvas);
  let lastEscapeMs = -Infinity;

  window.addEventListener('keydown', (e) => {
    if (!active()) return;
    // Stops F5, Tab, Backspace, Space and the function keys. Ctrl+W, Ctrl+T and Ctrl+N stay with the
    // browser unless the page is in fullscreen with a keyboard lock; beforeunload asks before closing.
    e.preventDefault();
    if (e.code === 'Escape') lastEscapeMs = performance.now();
    writer.key(e.code, true);
    if (e.key.length === 1 && !e.ctrlKey && !e.metaKey) writer.text(e.key.codePointAt(0));
    if (!e.shiftKey && !e.ctrlKey && !e.metaKey && !e.altKey && !e.getModifierState('AltGraph')) writer.keyCap(e.code, e.key);
  });
  window.addEventListener('keyup', (e) => {
    if (!active()) return;
    e.preventDefault();
    writer.key(e.code, false);
  });

  const setPosition = (e) => {
    if (locked()) return;
    const r = canvas.getBoundingClientRect();
    writer.position((e.clientX - r.left) / r.width, (e.clientY - r.top) / r.height);
  };
  canvas.addEventListener('mousemove', (e) => {
    if (!started) return;
    setPosition(e);
    writer.move(e.movementX, e.movementY);
  });
  canvas.addEventListener('mousedown', (e) => {
    if (!started) return;
    canvas.focus();
    setPosition(e);
    writer.button(e.button, true);
  });
  window.addEventListener('mouseup', (e) => {
    if (started) writer.button(e.button, false);
  });
  canvas.addEventListener('wheel', (e) => {
    if (!started) return;
    e.preventDefault();
    if (e.deltaY) writer.wheel(-Math.sign(e.deltaY));
  }, { passive: false });
  canvas.addEventListener('contextmenu', (e) => e.preventDefault());

  overlay.addEventListener('click', () => {
    canvas.focus();
    requestLock();
  });

  // Without Keyboard Lock, the browser takes the Escape that ends pointer lock, and the page never sees
  // that key. If the engine still wants the pointer, send it an Escape, so the game opens its menu.
  const sendEscape = () => {
    writer.key('Escape', true);
    setTimeout(() => writer.key('Escape', false), 100);
  };
  let hadLock = false;
  document.addEventListener('pointerlockchange', () => {
    log(`input: pointer ${locked() ? 'locked' : 'free'}`);
    if (!locked()) {
      writer.releaseAll();
      // Some browsers also deliver that Escape to the page; then the game has it already.
      if (hadLock && wantsLock && performance.now() - lastEscapeMs > 500) {
        log('input: pointer lock lost in play, sending Escape to the game');
        sendEscape();
      }
    }
    hadLock = locked();
    update();
  });
  document.addEventListener('pointerlockerror', () => log('input: pointer lock error'));
  window.addEventListener('blur', () => { if (started) writer.releaseAll(); });
  document.addEventListener('visibilitychange', () => { if (started && document.hidden) writer.releaseAll(); });
  window.addEventListener('beforeunload', (e) => { if (started) e.preventDefault(); });

  return {
    start() {
      started = true;
      canvas.tabIndex = 0;
      canvas.focus();
      update();
    },
    wantPointerLock(want) {
      wantsLock = want;
      log(`input: the engine ${want ? 'wants' : 'frees'} the pointer`);
      if (!want && locked()) document.exitPointerLock();
      update();
    },
  };
}
