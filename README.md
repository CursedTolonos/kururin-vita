# Kuru Kuru Kururin for PS Vita

Native fan port by CursedTolonos, based on the [Kururin decompilation](https://github.com/an1n-dya/kururin). Original game by Eighting and Nintendo. This project is unaffiliated with either company.

## Install

Install the VPK in VitaShell. Supply your own European cartridge dump at `ux0:data/kururin/baserom.gba`. Its SHA-1 is `6025ef597db2684ae064ffe22b4fd1d37941f887`. The app uses title ID `KURU00001` and stores saves at `ux0:data/kururin/kururin.sav`.

## Play together

Choose Versus, then **Create a Room**. Share the code with up to three friends. Each friend chooses **Join a Room** and enters the host code. Vitas on the same Wi-Fi use local discovery. Internet play uses direct UDP and depends on both networks allowing the connection.

## Native audio and source

Version 1.12 uses a native MP2K player adapted from [agbplay](https://github.com/ipatix/agbplay) at commit `a6032f1b2797e618292216a39811dc32d6f65ea7`. The ROM supplies the music sequences, instruments, samples, graphics, and level data. The physical GBA cartridge-transfer SDK is omitted. Vita room multiplayer uses the port's own networking.

Build on Linux or WSL with VitaSDK, its SDL2 package, GNU Make, Python 3.11 or newer, and Bash. Set VITASDK to the SDK installation and run `bash build.sh`. The build produces Kururin.vpk. For software licenses and upstream notices see NOTICE.md, LICENSE, LICENSES, and port/mp2k/NOTICE.md.

## Display pacing in 1.13

Launch normally for 60 fps. For 30 fps, hold the left shoulder button while starting the game and keep it held until the title appears. The choice lasts for the session. Both modes use the Vita display refresh as their clock. Half-rate drawing preserves game updates and input polling on each refresh.
