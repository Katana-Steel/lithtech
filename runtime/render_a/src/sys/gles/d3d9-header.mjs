// Reads the methods of a Direct3D 9 interface from d3d9.h, for the generators of this folder and of nulldib.
import { mkdirSync, writeFileSync } from "node:fs";
import { dirname, resolve } from "node:path";

// The methods of one DECLARE_INTERFACE_ block: { ret, name, args, outPtrs }, without the IUnknown methods.
export function interfaceMethods(text, iface) {
  const start = text.indexOf(`DECLARE_INTERFACE_(${iface},`);
  if (start < 0) throw new Error(`${iface} is not in the header`);
  let body = text.slice(text.indexOf("{", start) + 1, text.indexOf("};", start));
  body = body.replace(/\/\*[\s\S]*?\*\//g, "");
  body = body.split(/\s+/).filter(Boolean).join(" ");
  const methodRe = /STDMETHOD(?:_\(\s*([^,]+?)\s*,\s*(\w+)\s*\)|\((\w+)\))\s*\(\s*THIS_?\s*(.*?)\)\s*PURE\s*;/g;
  const methods = [];
  for (const m of body.matchAll(methodRe)) {
    const [ret, name] = m[2] ? [m[1], m[2]] : ["HRESULT", m[3]];
    if (["QueryInterface", "AddRef", "Release"].includes(name)) continue;
    const args = m[4].trim();
    const outPtrs = [...args.matchAll(/\*\s*\*\s*(\w+)\s*(?:,|$)/g)].map((p) => p[1]);
    methods.push({ ret, name, args, outPtrs });
  }
  return methods;
}

export function methodLine({ ret, name, args, outPtrs }, firstStatement) {
  const stmts = [firstStatement, ...outPtrs.map((p) => `if (${p}) *${p} = nullptr`)];
  if (ret === "HRESULT") stmts.push("return D3DERR_INVALIDCALL");
  else if (ret !== "void") stmts.push(`return (${ret})0`);
  return `    ${ret} STDMETHODCALLTYPE ${name}(${args}) override { ${stmts.join("; ")}; }`;
}

export function writeLines(out, lines) {
  mkdirSync(dirname(resolve(out)), { recursive: true });
  writeFileSync(out, lines.join("\n") + "\n");
}
