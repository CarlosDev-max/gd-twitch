import { contextBridge, ipcRenderer } from "electron";

contextBridge.exposeInMainWorld("gdt", {
  state: () => ipcRenderer.invoke("state"),
  run: (name: string, value?: unknown) => ipcRenderer.invoke("action", name, value),
  onState: (listener: (state: unknown) => void) => ipcRenderer.on("state", (_event, state) => listener(state)),
});
