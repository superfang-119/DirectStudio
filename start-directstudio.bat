@echo off
:: Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio | Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial
setlocal
cd /d "%~dp0"
pnpm --filter @directcut/studio dev
