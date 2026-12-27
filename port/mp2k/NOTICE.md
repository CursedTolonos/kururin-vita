# Native MP2K audio credits

Adapted from ipatix/agbplay, commit a6032f1b2797e618292216a39811dc32d6f65ea7. The upstream license is included in LICENSE-agbplay. This directory also includes fmt 11.2.0 at commit 40626af88bd7df9a5fb80be7b25ac85b122d6c21 with its license in LICENSE-fmt.

Vita adaptations include a verified-ROM buffer interface, native game-call adapter, per-player fades, portable sinc function, song restart fix, and VitaSDK build script. Source is provided for rebuilding and relinking the native player. The application uses the port's own audio output and does not include game sequences, instruments or sample banks.
