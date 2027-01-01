# Testing SignalEQ

## Offline tests on Linux

Run these commands from the repository root. Tests use synthetic audio and simulated endpoints. They do not open music apps, microphones or speakers. Generated files stay in `tests/build`.

| Command | Coverage |
| --- | --- |
| `bash tests/run.sh` | Profiles, filters, device selection, session isolation, startup logic, data migration, logs, rendering and UI interactions |
| `tests/attenuation.cpp` | Lowering and restoring session levels with simulated Windows sessions. Build it with Zig for `x86_64-windows-gnu` and run it on Windows or Wine |
| `SKIP_GUI=1 SANITIZE=1 bash tests/run.sh` | Non-UI tests with AddressSanitizer and UndefinedBehaviorSanitizer |
| `bash tests/sanitize_threads.sh` | Concurrent data transfer with ThreadSanitizer |
| `bash tests/check.sh 3601` | Clock drift, an accelerated hour of audio and a real-time simulation at 192 kHz |

Use a smaller argument such as `60` for a shorter real-time run. Run timing tests separately from builds and record late periods, underruns, inserted silence, restarts and reference mismatches. If the simulated clock falls behind by a full period, both virtual devices shift their next deadline. Physical hardware may continue playing during that delay.

## Windows 11 x64 checks

1. **Back up user data.** Record the default devices, app outputs, profile names and filter settings. Exit SignalEQ from the tray. Run `SignalEQ.exe --test` to check existing profiles without modifying them, startup entries or app routing.
2. **Migration.** In a test account, place a previous profile and logs in `%LOCALAPPDATA%\SpotifyEQ`. Check that test mode leaves them in place. Start normally and verify migration to `%LOCALAPPDATA%\SignalEQ`. Existing files take priority and conflicts go into `Altbestand`. Repeat the launch.
3. **Language and logs.** Change the language before configuring devices. Restart and check the window, tray, profile dialogs and device check. A test-mode change lasts for one session. In both languages, mark a dropout and look for `MARKER | Dropout reported` in the English log.
4. **Startup and tray.** Confirm a changed startup path. Check sign-in with a visible window and with tray startup. Disabling startup should disable the minimized option. SignalEQ must wait for the source app without launching it. Test reopening, profile switching, a second launch and Exit.
5. **Device selection.** Use low volume and a dedicated inaudible source output. Verify rejection of identical devices, a default device as the source, a busy output before reassignment and missing devices. Switch, unplug, reconnect and restart. Confirm device IDs persist and closing Settings discards unapplied routing changes.
6. **Isolation.** Play a second app and toggle Mute or a strong EQ filter. Only the selected app should change. Verify all Windows default roles and other app outputs. An unrelated session on an already assigned source output must neither stop the selected app nor authorize capture on its own. Changing the selected app's output externally must stop the EQ signal.
7. **Playback.** Pause, resume, skip tracks, restart the player and switch to another app after pausing the first. Restore earlier app assignments in the Windows volume mixer as needed.
8. **Formats.** At 192,000 Hz, verify stereo Float32 input and 12,288 kbit/s PCM. Select a different output rate and check both displays. Live measurements should disappear when input stops.
9. **Screen sharing.** Share the entire screen with audio. A viewer should hear only the processed sound, including after pausing, skipping tracks and restarting the player. Change the source app's slider in the volume mixer and check that the loudness follows. Exit SignalEQ and check that the source app plays at its normal level on its output. End SignalEQ in Task Manager, start it again and repeat the check.

## Installer and updates

Build both packages with `bash package.sh`. The build checks the embedded third-party notices, Windows version resources and portable ZIP contents.

Run `xvfb-run -a python3 tests/installer.py` with 64-bit Wine. The test creates a temporary prefix and checks installation, updates, shortcuts, startup entries, data preservation and removal. Add `--previous /path/to/previous/Setup.exe` to test an upgrade from a trusted earlier installer.

On Windows, try both setup languages. Check that running SignalEQ blocks setup. Exit the app and run the installer again. Check all four Start menu and desktop shortcut combinations, including Back and Next. Existing shortcuts should be preselected on updates. Clearing a box should remove that shortcut. Links to other applications must survive updates and removal. Verify that only one entry appears in Installed apps and that user data survives uninstallation.
