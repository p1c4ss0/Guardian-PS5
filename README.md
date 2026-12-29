# Guardian for PS5

Manage one child profile from a parent dashboard. Set a daily allowance across games, approve games and give extra time from a phone or computer. Guardian runs on the console and serves the dashboard over your home network.

**[Download Guardian 2.0.0 for PS5](https://github.com/p1c4ss0/Guardian-PS5/releases/download/v2.0.0/Guardian-v2.0.0-ps5.zip)** · [Release notes and source](https://github.com/p1c4ss0/Guardian-PS5/releases/tag/v2.0.0) · [License](LICENSE)

The beta was tested on firmware **14.42** with PS5Upload and PLDMGR 0.6.6. The 2.0.0 console build changes only the version text. The custom catalog installation has not been tested on hardware. Other firmware versions are unverified. This independent homebrew project is unaffiliated with Sony.

## Can I manage multiple children?

Version 2.0.0 pairs **one parent and one child**. Other profiles can stay on the console. Guardian does not count their playtime, apply the selected child’s approvals or suspend their games. Two children using the same selected profile share its timer and rules. Independent limits for multiple children are not supported. Do not run multiple copies of Guardian.

## Dashboard preview

These screenshots show the dashboard with fictional profiles, games and playtime. Sky has used 28 minutes and 36 seconds of a 45-minute allowance. The parent can grant extra time without changing the weekly schedule.

| [Desktop dashboard](screenshots/dashboard.png) | [Mobile playtime view](screenshots/mobile.png) |
| --- | --- |
| ![Desktop view with the playtime gauge, family profiles, daily limits and game approvals](screenshots/dashboard.png) | ![Mobile view with remaining time, active game and extra-time buttons](screenshots/mobile.png) |

## Before you start

- You need a PS5 that already supports loading homebrew ELF files, two existing local profiles and a trusted private network. Guardian does not install a loader.
- Use a browser that shows certificate details. Keep port **8765** private. Never forward it to the internet.
- Save game progress and close games first. Start on the adult Home screen in a fresh console session with Guardian autoload off. Supervise initial pairing because anyone who sees the TV code could claim setup.

## Install from PLDMGR

1. Open **Settings → Manage Sources → Add Source** in PS5 Payload Manager. Paste this custom catalog URL and select **Add**.

   ```text
   https://raw.githubusercontent.com/p1c4ss0/Guardian-PS5/main/payloads.json
   ```

2. Open **Get Payloads**, select the Guardian source, then download **Guardian**. The console needs internet access for this download. Daily use only needs your home network.
3. With the parent signed in and games closed, launch Guardian once from PLDMGR. Continue at **step 3** below. Add it to autoload only after pairing.

Already using the beta or a manual copy? Disable its autoload entry first and start a fresh session. Keep only one Guardian entry enabled across all sources. Version 2.0.0 uses the same saved settings as the 2.0 beta.

## Manual installation and pairing

1. Download the **PS5 ZIP** above and extract it. You need `Guardian.elf` from that folder. On macOS, open Terminal in the extracted folder and run `shasum -a 256 -c SHA256SUMS`. Expect `Guardian.elf: OK`. On Windows, compare `Get-FileHash .\Guardian.elf -Algorithm SHA256` with the supplied checksum.
2. In PS5Upload, select your console. Check the running processes for an existing Guardian instance. If absent, use the payload sender to select `Guardian.elf` and send it **once**. Wait for the shield notification. Never replace a running instance.
3. On the same network, visit the HTTPS address shown on the TV. The format is `https://<console-LAN-IP>:8765/`. The certificate is self-signed and changes at each launch. Before accepting a browser warning, verify the certificate IP and match the first **16 hexadecimal characters** of its SHA-256 fingerprint with the TV notification. Ignore spaces and colons. If the TV text is clipped, read the current `ready 0` line in `/data/guardian-v2.bin.startup` through PS5Upload. Stop if the fingerprint differs or cannot be verified.
4. Select **Show code on TV**. Enter the six-digit code within five minutes and select **Find profiles**. Check the parent profile and select the child. Guardian cannot infer ages. Confirm the displayed time offset, enter a new six-digit parent PIN twice and select **Save and open dashboard**. Keep the PIN private. There is no recovery screen.
5. If you already paired Guardian 2.0, select **Unlock dashboard** with your saved PIN. If setup appears unexpectedly, stop and check console storage. Version 1 settings do not migrate automatically.

## Use the dashboard

| Control | What to do |
| --- | --- |
| Playtime today | Read elapsed hours, minutes and seconds. The gauge shows the share used and time left. Adult play is excluded. |
| Daily allowance | Enter weekday and weekend **minutes** shared across games. Blank means unlimited. Zero means no time. |
| Custom days | Select a day and set its own limit. Green times indicate overrides. |
| Approved games | Enable each allowed title. Select **Refresh games** after installing games. New title IDs start unapproved. Replacing an app with the same ID keeps its approval. |
| Suspend restricted games | Off by default. When enabled, Guardian requests a return to Home for a restricted game or expired allowance. It does not force logout or close the game. Save progress regularly. |
| Extra time today | Grant 15, 30, 45 or 60 minutes. After a grant, the child can resume an approved game. Changing today's limit clears extra time. |
| Family profiles | Cached avatars appear when available. **Choose photo for this browser** stores a local thumbnail on that device only. |

Select **Save changes** after editing rules. Reload to confirm the values. For a first check, leave suspension off, open an approved game on the child profile and return to Home. The timer should start in the foreground and pause at Home. Guardian requests time warnings at 10, 5 and 1 minute remaining and at expiry.

Use **Lock dashboard** when finished. Only one browser session can be active. Sessions last 15 minutes or up to 12 hours with browser trust enabled. Five incorrect PIN attempts trigger a five-minute cooldown.

## Optional automatic startup

After pairing, use the installed PLDMGR entry (or store the ELF if you installed manually) and add it **once** at the end of the existing autoload list. Preserve other entries and delays. After restarting and starting your usual loader, look for one Guardian process and a fresh shield notification. Verify the new fingerprint and unlock with the same PIN. Confirm your controls before letting the child play.

To disable automatic startup, remove only Guardian from autoload. For an upgrade, disable the old entry, start a fresh session, verify Guardian is absent and follow the installation steps. Re-enable autoload only after checking the new version.

## Limits and troubleshooting

- Guardian needs to be running. It estimates foreground time, so focused menus and overlays can count. Unrecognised games and titles beyond the 256-entry catalogue are outside enforcement. Missing metadata may leave an ID or placeholder visible.
- The allowance resets at midnight using the fixed UTC offset captured at setup. Daylight saving changes do not adjust this automatically.
- If the dashboard is unavailable, check that the console and browser share a trusted network, the IP is current, one Guardian process is running and the startup record says `ready 0`. Avoid repeated launches. A storage error can disable enforcement.
- Protect `/data/guardian-v2.bin`. It stores the PIN verifier, profile mappings, rules and usage. Anyone with console file or code access can interfere with these controls. Never attach the file or personal screenshots to a public issue.

## Build from source

From the repository root, use Python 3.11.4 or newer and Apple clang. The build downloads and verifies Mbed TLS 3.6.8. The Mac test uses fictional profiles, loopback HTTPS and simulated suspension.

```sh
python3 console/v2/build.py --host
python3 -B console/v2/smoke.py
```

For the PS5 target, use clang with PS5 target support, Zig 0.13.0 at `.build/tools/ziglang/zig` and the [matching SDK build](https://github.com/ps5-payload-dev/sdk/actions/runs/51266289783) under `.build/fw1442/ps5-payload-sdk`. The SDK artifact may expire. Its [pinned source](https://github.com/ps5-payload-dev/sdk/tree/dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0) includes build instructions. Guardian checks the digest of `target/lib/crt1.o` before linking.

```sh
python3 console/v2/build.py
shasum -a 256 .build/v2/Guardian.elf
```

The shield PNG is included. To regenerate it from the repository root, run `python3 tools/shield.py`.

## License

Guardian is free software under [GNU GPL version 3](LICENSE) (GPL-3.0-only), without warranty. See [third-party notices and corresponding source](NOTICE.md) for the SDK runtime, linked C library components and Mbed TLS.
