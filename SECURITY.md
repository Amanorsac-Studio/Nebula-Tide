# Security

Nebula Tide and Nebula Tide X follow the Amanorsac Studio Security Standard
(AMS-SEC-001). To report a problem, write to the studio through
https://amanorsac.studio rather than opening a public issue.

## How the license works

- The app holds the studio's **public** key only. The private key is on the
  license server and is never in this repository, in a build or in a test.
- An activation is a signed statement for one key and one computer. For
  Nebula Tide X it also has to name the app. Anything else is refused.
- It works offline for 30 days after the last contact with the server.
- The key and the statement are stored encrypted, per user, in the product's
  own folder. The computer's id is random; nothing is read from the hardware.
- A release build of Nebula Tide X talks to `https://amanorsac.studio` only.
- Nebula Tide X asks for a key on macOS only. On Windows and Android it opens
  without one (`NEBULA_X_REQUIRE_LICENSE` is off there by default).

## What the app reads from outside

| What | Limits |
|---|---|
| License key | letters, digits and dashes, 24 characters |
| Server replies | 64 KB read at most; nothing in a proof is believed before its signature is checked |
| Imported audio (X) | 600 MB, loops up to 2 minutes, other sounds up to 10 |
| Songs, notes and saved settings | every number is clamped, every index checked |

## Release gate

Go through this before any installer is given to somebody.

- [ ] macOS: a computer without a key shows the key screen and makes no sound. Windows and Android: it opens and plays with no key screen and no License item in the menu
- [ ] `NebulaXLicenceTest` and the other tests pass; `NebulaXUiTest <folder> --lock` passes in a build with `NEBULA_X_REQUIRE_LICENSE=ON`
- [ ] The acceptance tests of the license standard (A1 to A12) pass against the live server with a real key
- [ ] The public key is in the binary exactly once, and no `localhost` fallback is
- [ ] No secrets in the code or the history: private keys, `service_role`, `sk_live_`, tokens
- [ ] Nothing is tracked or sent except what docs/PRIVACY.md says
- [ ] Terms and privacy pages are live, and the links on the key screen open them
- [ ] macOS installer signed, notarized and stapled
- [ ] Windows installer signed
- [ ] JUCE and the other third-party code are on versions without known serious problems
- [ ] The repository is as public or private as intended
