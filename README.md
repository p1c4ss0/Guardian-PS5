# Guardian for PS5

![Guardian for PS5 · Manage games and playtime from your phone. Sample dashboard showing a child’s remaining allowance.](screenshots/guardian.png)

<p align="center">
  <strong><a href="https://github.com/p1c4ss0/Guardian-PS5/releases/download/v2.3.2/Guardian.elf">Download Guardian.elf ↓</a> &nbsp; · &nbsp; <a href="#first-time-setup">First-time setup</a> &nbsp; · &nbsp; <a href="#update-guardian">Update Guardian</a></strong>
</p>
<p align="center">
  <a href="#dashboard-preview">Dashboard</a> &nbsp; · &nbsp; <a href="#troubleshooting">Troubleshooting</a> &nbsp; · &nbsp; <a href="https://github.com/users/p1c4ss0/projects/4">Roadmap</a> &nbsp; · &nbsp; <a href="https://github.com/p1c4ss0/Guardian-PS5/issues/new?template=feature.yml">Request a feature</a> &nbsp; · &nbsp; <a href="https://github.com/p1c4ss0/Guardian-PS5/issues/new?template=bug.yml">Report a bug</a> &nbsp; · &nbsp; <a href="https://github.com/p1c4ss0/Guardian-PS5/issues/new?template=help.yml">Get help</a>
</p>

Give each child their own daily allowance and approved games. When they need a few more minutes to finish a race, grant extra time from your phone without changing tomorrow’s limit. Guardian runs on your PS5 and works over your home network.

> [!IMPORTANT]
> **Requires a homebrew-enabled PS5 that can run `.elf` files.** Tested on firmware **14.42**. Other firmware versions are unverified. [Compatibility and limits](#limits)

## What's new in v2.3.2

**Guardian remembers which icons you hid for each child.** If a hidden game, homebrew app or Media shortcut reappears, Guardian checks the saved choice and hides it again once the PS5 returns to Home. It waits during gameplay.

1. Open **Application controls** on your phone and select the child.
2. If **Hide from child** is on and says **Still visible**, leave the PS5 at Home for a catalog check. This usually takes about 10–15 seconds. Guardian retries later if the library is busy.
3. To keep the app visible, turn the switch off and confirm with your PIN. This cancels a pending hide too.

Hiding only changes the icon for that child. To restrict launching a supported app, choose **Blocked** and enable **Suspend restricted games**. Media shortcuts that share a browser cannot be blocked independently.

### Automatic app discovery

- **The app list updates automatically.** Leave Application controls open. New and removed apps usually appear or disappear within about 10–15 seconds. Reinstalling the same title ID brings back its saved access rule. If the list changes while you’re editing, note your edits and reload before saving again.

### My Playtime on the TV

**Children can check their own time on the TV.** On a managed child’s profile, open **Media → Guardian Connect**. The clock shows time left, time played and the daily allowance, including extra minutes. When the day is unlimited, it shows time played. Press **Circle** to leave.

[![My Playtime on a sample child profile with 27 minutes and 35 seconds remaining](screenshots/playtime.png)](screenshots/playtime.png)

- **Choose when the day resets.** Parents can [set the family time zone](#set-the-family-time-zone) during setup or change it later. The upgrade keeps your current setting.
- **See time left after play.** When a child leaves a timed game for the PS5 Home screen, Guardian can send a remaining-time reminder. Unlimited days and expired balances skip this reminder.
- **Keep both screens open.** The child’s clock stays available while a parent checks the dashboard on a phone.

**Already using Guardian?** [Update from 2.2.x, 2.3.0 or 2.3.1](#signed-updates) or [install manually](#update-guardian). The clock lives in Guardian Connect. Sony’s profile selection screen stays unchanged.

### Parent controls

| Feature | How it works |
| --- | --- |
| **Application controls** | Choose Blocked, Timed or Untimed for each child. Set the default for new apps. |
| **Hide from child** | Hide or restore an icon with your PIN. Access rules stay separate. |
| **Multiple browsers** | Open the parent dashboard on your phone and computer at the same time. |
| **Trusted devices** | Remember a private browser for 30 days and sign other devices out. |
| **Signed updates** | Check for future releases in Guardian Connect or the dashboard. Automatic updates are optional. |

[Release notes, ZIP and checksums →](https://github.com/p1c4ss0/Guardian-PS5/releases/tag/v2.3.2)

## Dashboard preview

These earlier dashboard examples show a fictional child with **16 min 24 sec left**. A parent can add 15 minutes with one tap. Select either image to see it at full size.

| [Desktop dashboard](screenshots/dashboard.png) | [Phone dashboard](screenshots/mobile.png) |
| :---: | :---: |
| [<img src="screenshots/dashboard.png" width="350" alt="Family profiles, limits and game approvals on the desktop dashboard">](screenshots/dashboard.png) | [<img src="screenshots/mobile.png" width="270" alt="Mobile playtime clock, remaining allowance and extra-time controls">](screenshots/mobile.png) |

## First-time setup

**On the PS5** — Make sure you and your child have separate profiles. Close any games, select **your own adult profile** and stay on Home. Pair one child first. You can add more later. Profiles you do not add remain unrestricted.

**On your phone** — Connect to your home Wi-Fi. The PS5 can use Wi-Fi or a network cable on the same router. Keep your phone nearby and the TV in view. Pair privately so only you see the setup code.

### 1. Start Guardian once

Pick the row that matches what you already use. You only need **one** method.

| I already have… | Start here |
| --- | --- |
| PS5 Payload Manager on my PS5 | [Install from PLDMGR](#install-from-pldmgr) |
| PS5Upload on my computer | [Install with PS5Upload](#install-with-ps5upload) |
| The green Guardian shield on my TV | [Connect my phone](#connect-your-phone) |

#### Install from PLDMGR

1. Open **Payload Manager**. Select the gear icon **Settings → Manage Sources → Add Source**.
2. Copy the entire line below. Paste it into the address box and select **Add**.

   ```text
   https://raw.githubusercontent.com/p1c4ss0/Guardian-PS5/main/payloads.json
   ```

3. Open **Get Payloads**, choose **Guardian for PS5**, then download **Guardian v2.3.2**. If the old name appears, refresh the source. The PS5 needs internet access for this download.
4. Return to your downloaded payloads. Select **Guardian** and launch it once. Leave automatic startup off for now.

**Look at your TV.** When you see the green shield or a large QR code, [skip to step 2](#connect-your-phone). You’re done with PLDMGR for now.

#### Install with PS5Upload

1. On your computer, [download Guardian.elf](https://github.com/p1c4ss0/Guardian-PS5/releases/download/v2.3.2/Guardian.elf). Look in **Downloads**. You can send this file as it is. No ZIP or terminal needed.
2. Open **PS5Upload** and select your PS5. If it isn’t listed, go to **Connection → Add a PS5 → Scan** and select your console.
3. If you think Guardian may already be running, check **All processes and ports** for `Guardian.elf`. If you see it, skip to step 2 below.
4. Open **Payloads → Send payload**, choose the downloaded **Guardian.elf** file and send it **once**.

**Look at your TV.** You should see a green shield notification and, on first setup, a large QR code. Guardian runs in the background. After pairing, open **Media → Guardian Connect** on the parent profile to reopen the guide.

## Connect your phone

### 2. Scan the QR code on your TV

Open your phone’s **Camera**, point it at the TV and tap the link that appears. Leave the TV guide open while you check the connection.

**No QR code?** Press the PS button, open **Notifications** and find the latest green Guardian shield. Type the full address from that notification into the address bar at the top of your browser.

> **Example only** — If the PS5 address were `192.0.2.25`, you would enter `https://192.0.2.25:8765/`. Replace the numbers with your PS5’s address. Keep **https://** and **:8765/**. The dashboard uses a different address from PLDMGR.

### 3. Check the browser warning

Guardian saves a self-signed certificate. Verify it on first use, after an IP change and whenever the certificate changes. Your browser may say **Your connection is not private**. Before you enter a code or PIN, make sure you’re talking to your PS5.

1. On the TV, find **SHA-256** in the Guardian guide. Keep those first 16 letters and numbers in view.
2. In the browser, open the certificate details and find **SHA-256 fingerprint**. Compare its first 16 characters with the TV. Ignore spaces and colons.
3. Continue only if the address and fingerprint match. Press **Circle** on the controller to close the TV guide. Guardian keeps running.

<details>
<summary>I can’t see the fingerprint</summary>

If the browser hides certificate details, open the same address in a browser that shows them and complete setup there. If the TV text is cut off, use PS5Upload’s file browser to view `/data/guardian-v2.bin.startup`. Find the **ready 0** line and the characters after **SHA-256 prefix**. If you can’t verify the fingerprint or it differs, stop. Never forward port 8765 to the internet.

</details>

### 4. Pair your phone and choose your child

The **TV code** is temporary. The **parent PIN** is a different six-digit number you choose and keep private. These example screens use fictional profiles.

**On your phone**, tap **Show code on TV**. A six-digit code should appear on your PS5.

<img src="screenshots/pair.png" width="390" alt="Guardian setup screen with the Show code on TV button">

Enter that TV code on your phone within five minutes. Tap **Find profiles**.

<img src="screenshots/code.png" width="390" alt="Check your TV screen with the temporary code field and Find profiles button">

Check that **Parent** shows your name. Tap **Child** and select your child’s profile. Choose the **Family time zone** where the children play. Enter a new six-digit PIN twice and tap **Save and open dashboard**. Keep the PIN somewhere safe. There is no PIN recovery screen.

<img src="screenshots/child.png" width="390" alt="Example setup with fictional profiles, a family time zone and two empty PIN fields">

**You’re connected when you see the playtime clock.** Bookmark the page. Next time, tap **Unlock dashboard** and enter your parent PIN. If you’ve already paired and see setup unexpectedly, stop and check that your saved settings are available.

### 5. Try a 30-minute weekday limit

1. Under **Daily allowance**, enter **30** for weekdays. Leave weekends blank for unlimited time. Entering **0** means no time.
2. Under **Application controls**, choose **Timed** on one game for your child. Leave **Suspend restricted games** off for this first check. Tap **Save changes**.
3. On the PS5, switch to your child’s profile and open the approved game. Watch the timer advance on your phone. Go back to the PS5 Home screen. The timer should pause.
4. **Ready to enforce limits?** Turn on **Suspend restricted games** and tap **Save changes** again. Until you do this, Guardian tracks time and sends warnings only. When enabled, it can send your child back to Home when time runs out or a game is unapproved.

**Finished for today?** Tap **Lock dashboard** to keep Guardian running. **Stop Guardian** switches protection off until the next launch. To start Guardian automatically next time, see [automatic startup](#optional-automatic-startup).

### 6. Add another child

On the dashboard, go to **Other local profiles**, select the next child and tap **Add child**. Check the name before confirming. Select a child under **Manage playtime for** and repeat step 5. Each new child starts with unlimited time, no approved games and suspension off. The PIN, time zone and Guardian Connect preference are shared.

To remove a child, switch the PS5 to the parent profile. Select the child in the dashboard, tap **Remove child**, check the name and confirm with your PIN. This erases that child’s Guardian settings and tracked time. Their PS5 profile and game saves stay intact. At least one child must remain.

## Set the family time zone

1. Unlock the parent dashboard. Under **Daily allowance**, expand **Family time zone**.
2. Select the UTC offset for the home where the children play. For India, select **India (IST) · UTC+05:30**.
3. Check the next reset time. If the offset changed, tap **Apply time zone** and enter your parent PIN. Refresh once to confirm.

<img src="screenshots/time-zone.png" width="345" alt="Sample daily allowance with India selected and the next midnight reset shown">

The same midnight applies to every child. Their limits and playtime stay separate. Changing the offset keeps today’s recorded playtime and extra minutes. If the new local day has a different schedule, that schedule applies immediately. At the next midnight, daily usage and extra minutes reset.

Guardian uses a **fixed UTC offset**. Adjust it manually for daylight saving. Travelling with your phone will not move the family’s reset time.

## Use the dashboard

[Guardian Connect and stopping](#guardian-connect-and-stop-guardian) · [Automatic startup](#optional-automatic-startup) · [Troubleshooting](#troubleshooting)

| Control | What to do |
| --- | --- |
| Playtime today | Read elapsed hours, minutes and seconds. The gauge shows the share used and time left. Adult play is excluded. |
| Daily allowance | Enter weekday and weekend **minutes** shared across games. Blank means unlimited. Zero means no time. |
| Custom days | Select a day and set its own limit. Green times indicate overrides. |
| Application controls | **Timed** shares the daily allowance. **Untimed** stays available after expiry. **Blocked** returns to Home when suspension is on. Use **Refresh apps** if artwork or a name needs updating. Check **New apps** before granting access. |
| Hide from child | Save pending changes first. Tap the switch and confirm the app and child with your PIN. Toggle off to show it again. Switch profiles and return if the tile is cached. |
| Suspend restricted games | Off by default. When enabled, Guardian requests a return to Home for a restricted game or expired allowance. It does not force logout or close the game. Save progress regularly. |
| Extra time today | Grant 15, 30, 45 or 60 minutes. After a grant, the child can resume an approved game. Changing today's limit clears extra time. |
| Family profiles | Cached avatars appear when available. **Choose photo for this browser** stores a local thumbnail on that device only. |

Select **Save changes** after editing rules. Reload to confirm the values. For a first check, leave suspension off, open an approved game on the child profile and return to Home. The timer should start in the foreground and pause at Home. Guardian requests time warnings at 10, 5 and 1 minute remaining and at expiry.

**Visibility and access are independent.** An icon can disappear while the app remains accessible through other paths. Shared browser shortcuts cannot reliably be timed or suspended independently. Removing a managed child restores icons Guardian hid for that child. Before uninstalling Guardian, show hidden apps again. Stopping Guardian leaves hidden icons unchanged.

Use **Lock dashboard** when finished. Regular sessions last 15 minutes. Only select **Trust this browser for 30 days** on private devices. **Sign out other devices** keeps your current browser connected. Five incorrect PIN attempts trigger a five-minute cooldown.

## Guardian Connect and Stop Guardian

**On a child’s profile**, open **Media → Guardian Connect** to check My Playtime. The clock pauses when gameplay is in the background. The child sees only their own balance. A message in notification history reflects the time when it was sent. Reopen the clock for the current balance.

**On the parent profile**, the same tile opens the QR guide and update check. PIN-protected controls stay on your phone or computer.

Under **Guardian Connect** choose **First setup only** (default), **Every startup** or **Notifications only**, then save. The setting takes effect on the next launch. For the automatic guide, start at Home with games closed and the parent signed in. The shield notification still shows the address. Guardian must be running for the Media shortcut to work. The tile cannot start Guardian.

If single-title installation is unavailable, Guardian may request a console-wide registration scan. It checks for other staged apps first and skips the scan if the inventory is uncertain. Avoid installing other apps at the same time. If the shortcut is missing, check **Guardian Connect → Media shortcut** and use the numeric address in Notifications.

**Lock dashboard** signs out the browser and keeps protection running. **Stop Guardian** saves recorded time and turns off tracking, warnings and restrictions until the next launch. Save edits first, choose **Stop Guardian**, enter the parent PIN and confirm. Wait for Guardian.elf to disappear from PS5Upload before starting another copy. If saving fails, Guardian refuses to exit.

## Update Guardian

**Using 2.2.0, 2.2.1, 2.2.2, 2.3.0 or 2.3.1?** Go to [signed updates](#signed-updates). For older versions and private test builds, install this version manually once.

1. Save game progress. If your dashboard has **Stop Guardian**, use it and wait for Guardian.elf to exit. On 2.0.0, disable Guardian autoload and start a fresh console session with your usual loader.
2. **Back up** your current ELF, `/data/guardian-v2.bin` and its companion files privately before upgrading. Leave the original in place. Your 2.0.x PIN, settings and playtime carry over. Version 1 settings do not migrate automatically.
3. Update the existing Guardian entry in PLDMGR or send the new ELF once. Avoid duplicate autoload entries. Verify the fingerprint, unlock with your existing PIN and check the rules before enabling autoload.

> [!WARNING]
> Older versions may be unable to read new settings. To roll back, stop Guardian and restore the matching ELF and settings together. Changes since that backup will be lost.

### Signed updates

Back up your existing Guardian files first. Keep one original Guardian.elf in PLDMGR. Avoid installing other payloads during an update.

**Using automatic updates on 2.2.2, 2.3.0 or 2.3.1?** Leave Guardian and PLDMGR running. Guardian can install and relaunch in the background. Check the running version on the parent dashboard before doing anything manually. If it already says **2.3.2**, you’re done.

**Updating manually from 2.2.0, 2.2.1, 2.2.2, 2.3.0 or 2.3.1?**

1. Unlock the parent dashboard on your phone. Under **Guardian updates**, tap **Check for updates**. You can also start the check on the PS5 from the parent profile’s **Media → Guardian Connect**.
2. When you see **Version 2.3.2 verified and ready**, tap **Install for next launch** and enter your parent PIN. If it already says the update is saved, skip to step 3.
3. Save game progress. If the old version is still running and the new one is saved for next launch, tap **Stop Guardian**. Wait for Guardian.elf to exit, then launch the updated entry once in PLDMGR. Tracking and restrictions pause between launches. No PS5 restart is required.
4. Refresh the parent dashboard. Confirm **Running 2.3.2**, your existing rules and the family time zone. PLDMGR may still show an older label on a previously installed entry.

On 2.2.0 or 2.2.1, automatic mode can save the new file, but you still need to start it once. If a previous update is already saved, start that version first and check again. If Guardian cannot verify or replace your copy, follow the manual installation steps above.

### Automatic updates

In **Guardian updates**, turn on **Automatic stable updates** and confirm with the parent PIN. This is optional and off by default. Guardian checks GitHub daily and can install verified updates without another prompt. Playtime tracking works offline.

For automatic relaunch, use a managed local or catalog entry with PLDMGR running and its payload API enabled. Tested with PLDMGR 0.6.6. Guardian restarts in the background without opening the QR tutorial. Tracking can pause briefly. Reload the dashboard and unlock it again if needed. With automatic updates off, a manual update waits for the next launch.

Guardian keeps a versioned `.previous` file. If the new copy cannot take over, the old process tries to restore the previous ELF after checking both files. If you see a recovery warning, check the installed copy before stopping Guardian. Recovery covers startup through dashboard handoff. It cannot recover from power loss or a later crash.

## Optional automatic startup

After pairing, use the installed PLDMGR entry (or store the ELF if you installed manually) and add it **once** at the end of the existing autoload list. Preserve other entries and delays. After restarting and starting your usual loader, look for one Guardian process and a fresh shield notification. Verify the fingerprint and unlock with the same PIN. Confirm your controls before letting the child play.

To disable automatic startup, remove only Guardian from autoload. For an upgrade, disable the old entry, start a fresh session, verify Guardian is absent and follow the installation steps. Re-enable autoload only after checking the new version.

## Troubleshooting

| What you see | What to check |
| --- | --- |
| Empty response or no page | Type the full HTTPS address and port 8765. Check the console IP, same network and one running Guardian process. Guest Wi-Fi can isolate devices. |
| No QR on the TV | Check the shield notification. Already paired families skip the guide by default. Select **Every startup** for the next launch. |
| New game missing | Wait for installation to finish and give Guardian about 15 seconds. Try **Refresh apps** if needed. Missing titles retain saved slots. |
| Blank dashboard after uninstalling an app | Upgrade to v2.3.2. If the old dashboard only shows the toolbar, follow the [manual update steps](#update-guardian). Keep your settings files. |
| A hidden icon came back | Select the child. If **Hide from child** is on, leave the PS5 at Home for a scan. If off, enable it with your PIN. Switch profiles and return if the PS5 still shows a cached tile. |
| Child sees a page or HTTPS error in Media | Check the running version on the parent dashboard. Upgrade to 2.3.2, confirm the child is managed and reopen the tile from that profile. If you just switched users, wait a moment and choose **Try again**. |
| Time looks wrong after midnight | Check **Daily allowance → Family time zone** and the next reset. A new daily allowance can equal yesterday’s extra time. Check time played and extra minutes separately. |
| Dashboard closed after stopping | Launch Guardian again, verify the certificate and reload the page. |

## Limits

Guardian is independent homebrew, unaffiliated with Sony. On firmware 14.42, the v2.3.2 test build automatically hid six icons again for the child. All six stayed visible on the adult profile. Signed upgrades were tested with Mac fixtures. Cold-start autoload, a live midnight reset and a public automatic upgrade to this build still need PS5 verification.

- Guardian needs to be running. It estimates foreground time, so focused menus and overlays can count. Unrecognised games and titles beyond the 256-entry catalogue are outside enforcement. Missing metadata may leave an ID or placeholder visible.
- The return reminder uses PS5 system focus. Other menus can trigger it. The family clock uses a fixed UTC offset.
- If the dashboard is unavailable, check that the console and browser share a trusted network, the IP is current, one Guardian process is running and the startup record says `ready 0`. Avoid repeated launches. A storage error can disable enforcement.
- Protect `/data/guardian-v2.bin`. It stores the PIN verifier, profile mappings, rules and usage. Anyone with console file or code access can interfere with these controls. Keep `/data/guardian-v2.bin.tls` private too. It contains the HTTPS private key. Keep the .trusted, .auto and .visibility files private as well. Never attach these files or personal screenshots to a public issue.

<details>
<summary>Optional download check for advanced users</summary>

For the [PS5 ZIP](https://github.com/p1c4ss0/Guardian-PS5/releases/download/v2.3.2/Guardian-v2.3.2-ps5.zip), extract the folder first. On macOS, run `shasum -a 256 -c SHA256SUMS` there. On Windows, run `Get-FileHash .\Guardian.elf -Algorithm SHA256` in PowerShell and compare the result with the supplied checksum. You can also compare the direct ELF download with the [published SHA256SUMS](https://github.com/p1c4ss0/Guardian-PS5/releases/download/v2.3.2/SHA256SUMS).

</details>

To check the signed release manifest, download SHA256SUMS and SHA256SUMS.sig into the repository root and run `openssl dgst -sha256 -verify console/v2/production.pub -signature SHA256SUMS.sig SHA256SUMS`. Compare the ELF digest with the verified manifest. The signing public key’s SHA-256 fingerprint (DER) is `5e9b3cd329e1002e1e5c56b749f9892c25f63b05679b91c9fd9534c1b175bff2`.

## Community

**[💡 Request a feature](https://github.com/p1c4ss0/Guardian-PS5/issues/new?template=feature.yml) · [🐛 Report a bug](https://github.com/p1c4ss0/Guardian-PS5/issues/new?template=bug.yml) · [Get help](https://github.com/p1c4ss0/Guardian-PS5/issues/new?template=help.yml)**

[Browse feature requests](https://github.com/p1c4ss0/Guardian-PS5/issues?q=is%3Aissue%20is%3Aopen%20label%3Aenhancement) and add a 👍 to vote. Follow progress on the [live roadmap](https://github.com/users/p1c4ss0/projects/4) or read the [release plan](ROADMAP.md).

> [!NOTE]
> Issues are public. Leave out PINs, QR codes, profile names, network addresses and settings files.

## Build from source

From the repository root, use Python 3.11.4 or newer and Apple clang. The build downloads and verifies Mbed TLS 3.6.8 and SQLite 3.50.4. Use OpenSSL 3 or newer. The Mac test uses fictional profiles, loopback HTTPS and simulated suspension.

```sh
python3 console/v2/build.py --host
python3 -B console/v2/smoke.py
```

For the PS5 target, use clang with PS5 target support, Zig 0.13.0 at `.build/tools/ziglang/zig` and the [matching SDK build](https://github.com/ps5-payload-dev/sdk/actions/runs/51266289783) under `.build/fw1442/ps5-payload-sdk`. The SDK artifact may expire. Its [pinned source](https://github.com/ps5-payload-dev/sdk/tree/dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0) includes build instructions. Guardian checks the digest of `target/lib/crt1.o` before linking.

```sh
python3 console/v2/build.py --production
shasum -a 256 .build/v2/Guardian.elf
```

The shield PNG is included. To regenerate it from the repository root, run `python3 tools/shield.py`.

## License

Guardian is free software under [GNU GPL version 3](LICENSE) (GPL-3.0-only), without warranty. See [third-party notices and corresponding source](NOTICE.md) for the SDK runtime, linked C library components, Mbed TLS and the QR generator.
