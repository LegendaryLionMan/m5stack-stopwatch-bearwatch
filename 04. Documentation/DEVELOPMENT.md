# Bear Watch development

Open the [requirements](../00.%20Requirements/REQUIREMENTS.md), [module map](../02.%20Implementation/MODULES.md), and [verification matrix](../03.%20Testing/TESTING.md) before changing behavior. The [hardware notes](../docs/HARDWARE.md) cover board bring-up, AMOLED buffering, standby, and physical feedback. Use the [setup guide](../docs/SETUP.md) for USB and setup Wi-Fi, [data sources](../docs/DATA.md) for provider qualification, and [M5Stack sources and tools](M5STACK-ECOSYSTEM.md) for upstream board resources.

The native simulator expects Windows, MSYS2 UCRT64 with SDL2 under `C:\msys64\ucrt64`, and PlatformIO. Chromium checks use Node.js and an installed Chromium-based browser. Run the native and browser checks before the three ESP32 builds. `tools/embed_companion.py` regenerates the embedded owner card during firmware builds. Keep `include/watch_config.h`, runtime dumps, `.pio`, and `.qa` local.
