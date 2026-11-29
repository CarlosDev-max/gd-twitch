// Protocolo con el mod. Tiene que coincidir con src/core/Bridge.hpp del mod.
// Una línea por mensaje, campos separados por tabulador.

export function encode(fields: string[]): string {
  // un campo nunca puede inyectar otro campo u otra línea
  return fields.map((f) => f.replace(/[\t\r\n]/g, " ")).join("\t");
}

export function decode(line: string): string[] {
  return line.split("\t");
}
