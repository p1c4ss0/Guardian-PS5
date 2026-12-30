# Guardian for PS5

Set a daily playtime limit, approve games and grant extra time from your phone. Guardian runs on your PS5 and manages **one parent and one child profile**. Other profiles stay unrestricted. No account or computer is needed for everyday use.

**[Download Guardian v2.0.1 for PS5](https://github.com/p1c4ss0/Guardian-PS5/releases/download/v2.0.1/Guardian-v2.0.1-ps5.zip)** · [Release notes and checksums](https://github.com/p1c4ss0/Guardian-PS5/releases/tag/v2.0.1) · [Updating an existing installation](#update-guardian)

Tested on PS5 firmware **14.42** with PS5Upload and PLDMGR 0.6.6. Other firmware versions are unverified. This independent homebrew project is unaffiliated with Sony.

## Before you start

- Your PS5 must already be able to run homebrew ELF files. An ELF is the program you send to the console. Guardian does not install a loader.
- Make sure the parent and child each have a separate local PS5 profile. Children sharing one profile share its time and rules.
- Connect your phone or computer to the same trusted home network as the PS5. Wired Ethernet on the console is fine. Keep port **8765** private.
- Save your game, close it and sign in as the parent. Stay at Home. Keep the first pairing code private. Anyone who sees it could claim an unconfigured dashboard.

## Install from PLDMGR

**Choose just one installation method.** If you already use PS5 Payload Manager (PLDMGR), start here. Otherwise skip to [Install with PS5Upload](#install-with-ps5upload).

1. In PLDMGR, open **Settings → Manage Sources → Add Source**.
2. Paste this entire address and choose **Add**.

   ```text
   https://raw.githubusercontent.com/p1c4ss0/Guardian-PS5/main/payloads.json
   ```

3. Go to **Get Payloads**, select the Guardian source and download **Guardian v2.0.1**. This step needs internet access. The custom catalog is separate from the official listing.
4. Launch Guardian **once**. Leave automatic startup off until pairing is complete. Continue to [Connect your phone](#connect-your-phone).

## Install with PS5Upload

1. Download the [PS5 ZIP](https://github.com/p1c4ss0/Guardian-PS5/releases/download/v2.0.1/Guardian-v2.0.1-ps5.zip) on your computer and extract it. Pick **Guardian.elf** inside the folder. The source ZIP is for developers.
2. To check the download, open a terminal in the extracted folder. On macOS run `shasum -a 256 -c SHA256SUMS` and look for `Guardian.elf: OK`. On Windows run `Get-FileHash .\Guardian.elf -Algorithm SHA256` in PowerShell and compare the result with `SHA256SUMS`.
3. Select your PS5 in PS5Upload. Check **All processes and ports**. If Guardian is already running, skip sending it and use its dashboard address.
4. Otherwise open the payload sender, select **Guardian.elf** and send it **once**. Look for the green shield notification on the TV.

## Connect your phone

1. On first setup, scan the large QR on your TV with your phone camera. If it doesn't appear, open the shield notification and type the complete address into your browser. Include **https://** at the start and **:8765/** at the end. Use the PS5's address, not your phone's.
2. **Check the certificate before entering anything.** Each launch creates a self-signed certificate, so a browser warning is expected. Check the address and compare the first 16 characters of the certificate's SHA-256 fingerprint with the TV. Ignore spaces and colons. If the TV text is cut off, check the latest `ready 0` entry in `/data/guardian-v2.bin.startup` using PS5Upload. If you cannot compare them or they differ, stop. Use a browser with certificate details.
3. Press **Circle** to close the guide on TV. On the phone select **Show code on TV**. Enter those six digits within five minutes and tap **Find profiles**.
4. Check the parent name and select the child. Check the time offset. Create your own six-digit **parent PIN**, enter it twice and tap **Save and open dashboard**. Keep it safe. The TV code is temporary and there is no PIN recovery screen.
5. Bookmark the dashboard. Next time choose **Unlock dashboard** and enter the parent PIN. If you already paired and see setup again, stop and check that your saved data is available.

## Try a 30-minute weekday limit

1. In **Daily allowance**, enter **30** for weekdays. Leave weekends blank for unlimited time. Zero means no time.
2. In **Approved games**, turn on one game for the child. Leave **Suspend restricted games** off for this first check.
3. Select **Save changes**. Open the game as the child. Watch the timer advance on your phone, then return to PS5 Home and check that it pauses.
4. When you're ready, enable **Suspend restricted games** and save. An unapproved game or expired timer can send the child back to Home. Guardian does not log the child out. Save progress regularly.

## Dashboard preview

These screenshots show the dashboard with fictional profiles, games and playtime. Sky has used 28 minutes and 36 seconds of a 45-minute allowance. The parent can grant extra time without changing the weekly schedule.

| [Desktop dashboard](screenshots/dashboard.png) | [Mobile playtime view](screenshots/mobile.png) |
| --- | --- |
| ![Desktop view with the playtime gauge, family profiles, daily limits and game approvals](screenshots/dashboard.png) | ![Mobile view with remaining time, active game and extra-time buttons](screenshots/mobile.png) |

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

## Guardian Connect and Stop Guardian

Under **Guardian Connect** choose **First setup only** (default), **Every startup** or **Notifications only**, then save. The setting takes effect on the next launch. For the automatic guide, start at Home with games closed and the parent signed in. The shield notification still shows the address. There is no permanent Media tile in this version.

**Lock dashboard** signs out the browser and keeps protection running. **Stop Guardian** saves recorded time and turns off tracking, warnings and restrictions until the next launch. Save edits first, choose **Stop Guardian**, enter the parent PIN and confirm. Wait for Guardian.elf to disappear from PS5Upload before starting another copy. If saving fails, Guardian refuses to exit.

## Update Guardian

1. Save progress and close games. Keep `/data/guardian-v2.bin` in place. Version 2.0.1 reads existing 2.0 settings. Version 1 settings do not migrate automatically.
2. If **Stop Guardian** is available, use it as described above. For 2.0.0, disable Guardian autoload and start a fresh console session with your normal loader. Confirm no Guardian process is running.
3. Update the saved Guardian entry or send the new ELF once using one installation method above. Avoid duplicate autoload entries. Verify the new fingerprint, unlock with your existing PIN and check your rules.

## Optional automatic startup

After pairing, use the installed PLDMGR entry (or store the ELF if you installed manually) and add it **once** at the end of the existing autoload list. Preserve other entries and delays. After restarting and starting your usual loader, look for one Guardian process and a fresh shield notification. Verify the new fingerprint and unlock with the same PIN. Confirm your controls before letting the child play.

To disable automatic startup, remove only Guardian from autoload. For an upgrade, disable the old entry, start a fresh session, verify Guardian is absent and follow the installation steps. Re-enable autoload only after checking the new version.

## Troubleshooting

| What you see | What to check |
| --- | --- |
| Empty response or no page | Type the full HTTPS address and port 8765. Check the console IP, same network and one running Guardian process. Guest Wi-Fi can isolate devices. |
| No QR on the TV | Check the shield notification. Already paired families skip the guide by default. Select **Every startup** for the next launch. |
| New game missing | Select **Refresh games**, approve the game if appropriate and save. |
| Dashboard closed after stopping | Launch Guardian again, verify the new certificate and reload the page. |

## Limits

- Guardian needs to be running. It estimates foreground time, so focused menus and overlays can count. Unrecognised games and titles beyond the 256-entry catalogue are outside enforcement. Missing metadata may leave an ID or placeholder visible.
- The allowance resets at midnight using the fixed UTC offset captured at setup. Daylight saving changes do not adjust this automatically.
- If the dashboard is unavailable, check that the console and browser share a trusted network, the IP is current, one Guardian process is running and the startup record says `ready 0`. Avoid repeated launches. A storage error can disable enforcement.
- Protect `/data/guardian-v2.bin`. It stores the PIN verifier, profile mappings, rules and usage. Anyone with console file or code access can interfere with these controls. Never attach the file or personal screenshots to a public issue.

## Planned for v2.1

- Permanent Guardian Connect Media shortcut
- Persistent HTTPS certificate and an optional Let's Encrypt setup for domain owners
- Local discovery via `guardian.local`
- Separate allowances and approvals for multiple children

These are development goals. They are not included in 2.0.1.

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

Guardian is free software under [GNU GPL version 3](LICENSE) (GPL-3.0-only), without warranty. See [third-party notices and corresponding source](NOTICE.md) for the SDK runtime, linked C library components, Mbed TLS and the QR generator.
