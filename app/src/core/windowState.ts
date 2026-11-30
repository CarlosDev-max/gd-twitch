// Tamaño y lugar de la ventana, para abrirla como se dejó

export interface Bounds {
  x: number;
  y: number;
  width: number;
  height: number;
}

export interface Area {
  x: number;
  y: number;
  width: number;
  height: number;
}

/**
 * Devuelve lo guardado solo si es válido y la ventana quedaría a la vista en alguna pantalla.
 * (Al desconectar un monitor, la posición vieja puede caer fuera de todo.)
 */
export function restoreBounds(saved: unknown, screens: Area[]): Bounds | undefined {
  const b = saved as Partial<Bounds> | undefined;
  if (!b || ![b.x, b.y, b.width, b.height].every((n) => typeof n === "number" && Number.isFinite(n))) return undefined;
  const bounds = b as Bounds;
  if (bounds.width < 200 || bounds.height < 200) return undefined;
  // tiene que verse un pedazo de la barra de título para poder agarrarla
  const visible = screens.some(
    (s) =>
      bounds.x + bounds.width > s.x + 80 &&
      bounds.x < s.x + s.width - 80 &&
      bounds.y >= s.y - 10 &&
      bounds.y < s.y + s.height - 40,
  );
  return visible ? bounds : undefined;
}
