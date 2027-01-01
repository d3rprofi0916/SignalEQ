# SignalEQ

SignalEQ is a parametric equalizer for Windows 11 x64. Shape the sound of one app while other apps and Windows default devices keep their existing settings. No extra drivers or administrator rights are required.

- Adjust up to 64 filters, view the live spectrum and save profiles. Import and export Equalizer APO text files.
- Choose English or German in **Settings → Language**. Diagnostic logs always use English.
- Start with Windows, optionally in the tray. SignalEQ waits for your player to start.

## [Download SignalEQ](https://github.com/d3rprofi0916/SignalEQ/releases)

Close SignalEQ from the tray first. Run `SignalEQ-v1.0.1-Setup-x64.exe` to install for the current user, or extract `SignalEQ-v1.0.1-Portable-x64.zip` and launch `SignalEQ.exe`. Both builds are unsigned, share your existing profiles and include third-party notices under **Settings → Licenses**.

On the **Shortcuts** page, select **Start menu**, **Desktop**, both or neither. Only the Start menu is selected by default. Updates preselect the shortcuts that still exist.

**Updates are manual.** Exit SignalEQ from the tray, run the latest installer and choose **Update**. The installer replaces the existing copy and keeps your profiles, settings and startup entry. It does not check online or compare version numbers.

To uninstall, use Windows **Installed apps**. Your profiles, settings and logs are kept.

## Quick start

You need **two separate audio outputs**. The first carries the original audio and must be inaudible. The second plays the processed sound through your headphones or speakers.

1. Run `SignalEQ.exe` and play audio at low volume. In **Settings**, click **Check devices** and select the source app.
2. Set **Source output** to an unused, active output such as an unconnected digital port. It must not be a Windows default device or mirrored to another device.
3. Choose your **Playback output** and click **Apply**. Use **Mute** to check that the original audio is inaudible.

While running, SignalEQ lowers the source app by about 60 dB on the source output and restores the level in its own capture without changing the samples. Sharing your entire screen in apps such as Discord then transmits only the processed sound. Sharing only the source app's window is nearly silent. SignalEQ restores the level when it stops. After a forced shutdown, start SignalEQ, play audio and choose **Exit** from the tray.

If the player is missing, play audio and check devices again. If it stays on the wrong output, restart the player. Protected content can produce silence. Keep the volume low.

Windows remembers the selected app's output after SignalEQ exits. To restore direct playback, set that app's output to **Default** in the Windows volume mixer.

[Ausführliche Anleitung auf Deutsch](README.de.md)

Profiles and settings are stored in `%LOCALAPPDATA%\SignalEQ`. Run `SignalEQ.exe --test` for a session without saving settings. `SignalEQ.exe --remove` deletes shared settings, profiles, logs and the matching startup entry after confirmation.

## Build and test

On Linux, use Zig 0.14.1 to build the unsigned Windows executable. The offline tests require g++ with C++17 and Open Sans fonts (`fonts-open-sans` on Debian).

```bash
bash build.sh
bash tests/run.sh
```

To build both packages and SHA-256 checksums in `build/v1.0.1/`, run `bash package.sh` with Python 3 and NSIS 3.11 or later with amd64 Unicode support. To test setup in a disposable 64-bit Wine prefix, run `xvfb-run -a python3 tests/installer.py`.

The tests simulate audio devices. Verify routing and playback on Windows with your own hardware. Third-party license notices are in [licenses](licenses).

SignalEQ was developed with assistance from OpenAI Codex.
