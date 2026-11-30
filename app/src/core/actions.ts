// Qué puede hacer cada recompensa de puntos del canal.
// Los nombres de efectos coinciden con los del mod (ajustes effect-<nombre>).

export const ACTIONS = [
  { id: "ignore", label: "No hacer nada", needsInput: false },
  { id: "request", label: "Pedir un nivel (el texto es el ID)", needsInput: true },
  { id: "effect:viewer", label: "Efecto que elige el espectador", needsInput: true },
  { id: "effect:flip", label: "Efecto: dar vuelta (flip)", needsInput: false },
  { id: "effect:mirror", label: "Efecto: espejo (mirror)", needsInput: false },
  { id: "effect:tilt", label: "Efecto: inclinar (tilt)", needsInput: false },
  { id: "effect:zoom", label: "Efecto: zoom", needsInput: false },
  { id: "effect:shake", label: "Efecto: temblor (shake)", needsInput: false },
  { id: "effect:dark", label: "Efecto: oscuridad (dark)", needsInput: false },
  { id: "effect:invisible", label: "Efecto: invisible", needsInput: false },
  { id: "effect:wave", label: "Efecto: mareo (wave)", needsInput: false },
] as const;

export function isAction(value: unknown): value is string {
  return ACTIONS.some((a) => a.id === value);
}
