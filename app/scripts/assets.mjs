import { copyFileSync, mkdirSync } from "node:fs";
mkdirSync("dist/src/renderer", { recursive: true });
for (const file of ["index.html", "style.css"]) copyFileSync(`src/renderer/${file}`, `dist/src/renderer/${file}`);
