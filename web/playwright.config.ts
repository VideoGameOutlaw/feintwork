import { defineConfig } from "@playwright/test";

export default defineConfig({
  testDir: "e2e",
  timeout: 60_000,
  webServer: { command: "node serve.mjs 4173", url: "http://127.0.0.1:4173/", reuseExistingServer: false },
  use: { baseURL: "http://127.0.0.1:4173/", browserName: "chromium" },
});
