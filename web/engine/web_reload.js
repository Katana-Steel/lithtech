// Side module reset for the browser build. Emscripten's dlclose does nothing, so a module that the
// engine closes and opens again (the server objects, once per game session) keeps its globals from
// the last session. A native dlclose runs the module's static destructors and unmaps its data; the
// next dlopen maps fresh data and runs its constructors. These functions do the same in place:
//   web_side_module_clear: after __cxa_finalize, zero the module's memory and copy its data segments
//     from the .so file again (the state of a fresh instantiation, before relocations);
//   web_side_module_init: apply the data relocations and run the static constructors.

addToLibrary({
  $webSideModule__deps: ['$LDSO', '$FS'],
  $webSideModule: {
    lib(handle) {
      const lib = LDSO.loadedLibsByHandle[handle];
      if (!lib || !lib.exports || !lib.name) return null;
      return lib;
    },

    // Returns [{ offset, bytes }] of the active data segments, offsets relative to __memory_base.
    dataSegments(binary) {
      let pos = 8;
      const u8 = binary;
      const leb = () => {
        let result = 0, shift = 0, b;
        do { b = u8[pos++]; result |= (b & 0x7f) << shift; shift += 7; } while (b & 0x80);
        return result >>> 0;
      };
      const sleb = () => {
        let result = 0, shift = 0, b;
        do { b = u8[pos++]; result |= (b & 0x7f) << shift; shift += 7; } while (b & 0x80);
        if (shift < 32 && (b & 0x40)) result |= (~0 << shift);
        return result;
      };
      const name = () => { const n = leb(); const s = new TextDecoder().decode(u8.subarray(pos, pos + n)); pos += n; return s; };
      let memoryBaseGlobal = -1;
      const segments = [];
      while (pos < u8.length) {
        const id = u8[pos++];
        const size = leb();
        const end = pos + size;
        if (id === 2) {
          let globals = 0;
          for (let n = leb(); n > 0; n--) {
            const module = name();
            const field = name();
            const kind = u8[pos++];
            if (kind === 0) leb();
            else if (kind === 1) { pos++; const f = leb(); leb(); if (f & 1) leb(); }
            else if (kind === 2) { const f = leb(); leb(); if (f & 1) leb(); }
            else if (kind === 3) {
              pos += 2;
              if (module === 'env' && field === '__memory_base') memoryBaseGlobal = globals;
              globals++;
            } else if (kind === 4) { pos++; leb(); }
            else throw new Error(`import kind ${kind}`);
          }
        } else if (id === 11) {
          for (let n = leb(); n > 0; n--) {
            const flags = leb();
            if (flags === 1) throw new Error('passive data segment');
            if (flags === 2) leb();
            let offset = 0;
            const stack = [];
            for (let op = u8[pos++]; op !== 0x0b; op = u8[pos++]) {
              if (op === 0x41) stack.push(sleb());
              else if (op === 0x23) {
                const g = leb();
                if (g !== memoryBaseGlobal) throw new Error(`data offset uses global ${g}`);
                stack.push(0);
              } else if (op === 0x6a) stack.push(stack.pop() + stack.pop());
              else throw new Error(`data offset opcode 0x${op.toString(16)}`);
            }
            offset = stack.pop();
            const len = leb();
            segments.push({ offset, bytes: u8.subarray(pos, pos + len) });
            pos += len;
          }
        }
        pos = end;
      }
      return segments;
    },
  },

  web_side_module_clear__deps: ['$webSideModule'],
  web_side_module_clear: (handle) => {
    const lib = webSideModule.lib(handle);
    if (!lib) return 0;
    const memoryBase = {{{ makeGetValue('handle', C_STRUCTS.dso.mem_addr, '*') }}};
    const memorySize = {{{ makeGetValue('handle', C_STRUCTS.dso.mem_size, 'i32') }}};
    try {
      const segments = webSideModule.dataSegments(FS.readFile(lib.name));
      HEAPU8.fill(0, memoryBase, memoryBase + memorySize);
      for (const { offset, bytes } of segments) HEAPU8.set(bytes, memoryBase + offset);
      err(`web reload: ${lib.name}: cleared ${memorySize} bytes at ${memoryBase}, ${segments.length} data segments`);
      return 1;
    } catch (e) {
      err(`web reload: ${lib.name}: cannot clear the module data (${e.message}); it keeps its state`);
      return 0;
    }
  },

  // The module's memory: its data, its bss and its __dso_handle, which its __cxa_atexit calls pass.
  web_side_module_range__deps: ['$webSideModule'],
  web_side_module_range: (handle, basePtr, sizePtr) => {
    if (!webSideModule.lib(handle)) return 0;
    {{{ makeSetValue('basePtr', 0, makeGetValue('handle', C_STRUCTS.dso.mem_addr, '*'), '*') }}};
    {{{ makeSetValue('sizePtr', 0, makeGetValue('handle', C_STRUCTS.dso.mem_size, 'i32'), 'i32') }}};
    return 1;
  },

  web_side_module_init__deps: ['$webSideModule'],
  web_side_module_init: (handle) => {
    const lib = webSideModule.lib(handle);
    if (!lib) return 0;
    lib.exports['__wasm_apply_data_relocs']?.();
    lib.exports['__wasm_call_ctors']?.();
    err(`web reload: ${lib.name}: relocations applied, static constructors run again`);
    return 1;
  },
});
