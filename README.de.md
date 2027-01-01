# SignalEQ für Windows 11 x64

[English](README.md) · [Testverfahren](tests/README.md)

SignalEQ verarbeitet die lokale Tonausgabe einer ausgewählten App mit einem parametrischen Stereo-EQ. Das Programm ist unsigniert und benötigt weder zusätzliche Treiber noch Administratorrechte.

Unter **Einstellungen → Sprache** lässt sich sofort zwischen Deutsch und Englisch wechseln. In der englischen Oberfläche heißt der Menüpunkt **Settings → Language**. Neue Installationen starten auf Englisch, vorhandene Profile zunächst auf Deutsch. SignalEQ speichert die Auswahl unabhängig von der Gerätezuordnung in `%LOCALAPPDATA%\SignalEQ\language.txt`. Im Testmodus gilt sie nur für die aktuelle Sitzung.

## Installation und portable Ausgabe

SignalEQ vor dem Wechsel im Tray beenden. Das Setup installiert unter `%LOCALAPPDATA%\Programs\SignalEQ` für das aktuelle Benutzerkonto. Unter **Verknüpfungen** kannst du **Startmenü** und **Desktop** unabhängig voneinander auswählen oder beide abwählen. Bei der ersten Installation ist nur das Startmenü vorausgewählt. Bei Updates sind die noch vorhandenen Verknüpfungen markiert. Für ein Update die App über das Tray beenden, das neueste Setup starten und **Aktualisieren** wählen. Das Setup ersetzt die installierte Kopie im selben Ordner und behält Profile, Einstellungen und Autostart. Es prüft weder online auf Updates noch vergleicht es Versionsnummern. Die portable Ausgabe lässt sich direkt nach dem Entpacken starten. Beide Varianten verwenden dieselben Benutzerdaten. Lizenzhinweise stehen unter **Einstellungen → Lizenzen**.

Die Deinstallation über **Einstellungen → Apps → Installierte Apps** entfernt die installierte Anwendung und ihren eigenen Autostart. Profile, Sprache, Protokolle und die Windows-Zuordnung bleiben erhalten. Für direkten Ton vorher die Quell-App im Windows-Lautstärkemixer auf Standard zurückstellen.

## Signalweg

1. **Quell-App** in den Einstellungen wählen. Die Liste zeigt beim Öffnen der Einstellungen nur die EXE-Namen aktiver, eindeutig zugeordneter Windows-Audiositzungen, z. B. „Spotify.exe“. Mehrere Sitzungen derselben App ergeben nur einen Eintrag. Der Name einer gespeicherten Quelle bleibt bei geschlossener App im Auswahlfeld sichtbar. Wenn eine App fehlt, während der Wiedergabe „Geräte prüfen“ wählen. TIDAL, Amazon Music, Apple Music und andere Player können als Quelle dienen, wenn sie einen eindeutig identifizierbaren, erfassbaren Audioprozess bereitstellen. Windows kann für geschützte Inhalte Stille liefern. Bei Browsern können mehrere Tabs zum selben Prozessbaum gehören. Remote-Wiedergabe und exklusive Ausgabemodi sind ungeeignet.
2. **Quell-Ausgang** ist ein eigener, aktiver, unhörbarer Windows-Wiedergabeendpunkt ohne Standardrolle. Ein ungenutzter Digitalanschluss eignet sich dafür. Windows gibt das Originalsignal dort weiterhin aus, im Betrieb um etwa 60 dB abgesenkt (siehe [Bildschirmübertragungen](#bildschirmübertragungen)). Die App kann angeschlossene Hardware und Spiegelungen nicht erkennen. Bei einer neuen Auswahl muss der Nutzer bestätigen, dass der Ausgang unhörbar ist. Vor einer neuen Zuweisung blockiert ein anderer eindeutig zugeordneter aktiver Prozess den Ausgang. Spielt die gewählte App bereits auf dem richtigen Ausgang, unterbrechen separate Sitzungen ihren Prozess-Loopback nicht. SignalEQ selbst und Sitzungen ohne eindeutige Prozesskennung gelten nicht als Beleg für eine andere App. Keine dieser zusätzlichen Sitzungen kann die Aufnahme freigeben.
3. **Wiedergabeausgang** ist das angeschlossene Gerät für den bearbeiteten Ton. Es darf das Standardgerät sein. Beide Ausgänge werden anhand ihrer Gerätekennungen gespeichert. Identische, fehlende oder ungeeignete Geräte blockieren die Verarbeitung. Es gibt keinen automatischen Wechsel auf einen anderen Endpunkt.
4. „Übernehmen“ erlaubt SignalEQ, die Windows-Ausgabe **nur für die ausgewählte App** zu speichern. Bei abweichender Ausgabe verwendet der Überwachungsthread die interne Windows-11-Schnittstelle [AudioPolicyConfig](https://github.com/File-New-Project/EarTrumpet/blob/master/EarTrumpet/Interop/MMDeviceAPI/IAudioPolicyConfigFactoryVariantFor21H2.cs) für die Rollen Multimedia und Konsole. Die Identität wird vor jedem Schreibzugriff anhand des offenen Prozesses, der Startzeit und des Pfads bzw. der Paketfamilie geprüft. Im Testmodus und bei einer unverändert geladenen Route im alten Dateiformat erfolgt kein Schreibzugriff auf die Windows-Audiozuordnung. Windows-Standardgeräte und andere Apps bleiben unberührt.
5. Die Schnittstelle ist undokumentiert und kann sich ändern. Das Ergebnis wird unabhängig anhand der tatsächlichen Audiositzungen auf **allen** aktiven Ausgängen geprüft. Nur bei eindeutiger Zuordnung zum Quell-Ausgang beginnt die Verarbeitung. Bei einer externen Änderung stoppt die bisherige Kette. „Neu prüfen“ erlaubt einen weiteren Versuch. Falls nötig die App neu starten oder in Windows nur ihre Ausgabe manuell zuweisen. Windows kann die Zuordnung auch nach einem Wechsel der Quell-App oder nach dem Beenden behalten. Für direkten Ton die betreffende App im Windows-Lautstärkemixer wieder auf „Standard“ setzen.
6. Der Windows-Prozess-Loopback erfasst ausschließlich den geprüften Prozessbaum, keinen Endpunktmix und kein Mikrofon. Er darf keine erkannten fremden Unterprozesse enthalten. Für klassische Programme wird der vollständige Pfad gespeichert, für Store-Apps die Paketfamilie und der EXE-Name. Für die bisherige Spotify-Auswahl gelten die bisherigen Installationspfade bzw. die bekannte Store-Paketfamilie. Eine Signaturprüfung findet nicht statt. Ein eigener ereignisgesteuerter WASAPI-Stream spielt auf dem Wiedergabeausgang. Es werden keine Audiodateien geschrieben und keine Daten übertragen.

Ohne Quell-App prüft SignalEQ ungefähr einmal pro Sekunde die Prozessliste. Es startet keine Quell-App und öffnet in dieser Zeit keine Audiostreams. Im Betrieb überwacht ein eigener Thread Sitzungen und Endpunkte anhand von Windows-Benachrichtigungen und regelmäßigen Kontrollen. Im aktiven Zustand wartet er zwischen zwei Prüfungen bis zu 160 ms. Ereignisse können eine frühere Prüfung auslösen. Inaktivität sperrt die Freigabe neuer Daten, während bestätigte Audioblöcke noch auslaufen können. Höchstens 250 ms neue Daten werden im Arbeitsspeicher bis zur erneuten Prüfung zurückgehalten. Bei zu langer Wartezeit werden unbestätigte Daten verworfen. Ein bestätigter Geräte- oder Prozesswechsel beendet die alte Kette. Eine länger als eine Sekunde ausbleibende Routenkontrolle sperrt die Verarbeitung. Windows bietet keine atomare Umschaltung. Vor einem Wechsel die bisherige Quelle pausieren.

## Bildschirmübertragungen

Programme wie Discord nehmen bei der Übertragung des ganzen Bildschirms den Ton aller anderen Prozesse auf, unabhängig vom Ausgang. Ohne Gegenmaßnahme hören Zuschauer deshalb das Original und zusätzlich die verzögerte Ausgabe von SignalEQ.

Im Betrieb senkt SignalEQ die Kanalpegel der Quell-App auf dem Quell-Ausgang auf 1/1024 ab und hebt die eigene Aufnahme um denselben Faktor an. Eine Zweierpotenz ändert im Float32-Signal nur den Exponenten. Die Abtastwerte bleiben dabei erhalten. Der Regler und die Stummschaltung im Windows-Lautstärkemixer sind davon getrennt und wirken wie bisher. Jedes Aufnahmepaket wird vor dem Anheben geprüft. Ton mit Originalpegel wird nicht verstärkt. Lässt sich der Pegel nicht setzen oder bestätigen, bleibt die Quelle unverändert und das Protokoll enthält einen Hinweis.

Beim Stoppen, bei einem Gerätewechsel und beim Beenden stellt SignalEQ den Pegel wieder her. Nach einem harten Abbruch kann die Absenkung bestehen bleiben. Dann SignalEQ erneut starten, in der Quell-App etwas abspielen und SignalEQ über das Tray beenden. Auch im Testmodus wird der Pegel vorübergehend abgesenkt.

Wer nur das Fenster der Quell-App überträgt oder nur diese App aufnimmt, erhält während des Betriebs nahezu Stille. Stattdessen den ganzen Bildschirm übertragen.

## Audiopuffer und Fehlerbehandlung

Capture, DSP und Render besitzen jeweils einen eigenen Thread und tauschen Daten über vorab reservierte Ringpuffer mit je einem Schreiber und einem Leser aus. Die zeitkritischen Schleifen führen keine Sitzungsabfragen, Geräteenumerationen, Dateizugriffe oder FFTs aus. Für diese drei Threads wird die Windows-Multimediaplanung MMCSS angefordert. Ob Windows sie gewährt hat, steht im Log. Der DSP bearbeitet höchstens 5 ms pro Block. Eine eigene Übergabe mit drei Speicherplätzen überträgt neue Einstellungen. Bei langsamer Anzeige werden nur Daten für die Visualisierung ausgelassen.

WASAPI wird um 100 ms Kapazität gebeten. Die tatsächlich bereitgestellte Länge wird ausgelesen. Üblicherweise werden 60 ms an das Gerät übergeben, weitere 40 ms liegen anfangs in der Software. Das entspricht bei 192 kHz 11.520 und 7.680 Stereo-Frames. Der Sollvorrat ist kein Messwert der akustischen Latenz. Nach einem längeren Abstand der Renderaufrufe wandern bis zu 30 ms des vorhandenen Vorrats zum Gerät. Nach stabilen Intervallen von je zwei Minuten geht der Anteil schrittweise zurück. Ein anhaltender Engpass kann den Software-Sollwert in 10-ms-Schritten bis 95 ms erhöhen. Nach jeweils 30 ruhigen Sekunden sinkt er um 2 ms bis auf 40 ms.

Der Taktregler betrachtet die Gesamtbelegung einschließlich der noch beim DSP liegenden Frames und des Gerätepuffers. Er glättet den Fehler über etwa 1,5 s und ignoriert kleine Abweichungen bis 6 ms. Die Korrektur ist auf ±1.500 ppm und eine Änderung um höchstens 300 ppm pro Sekunde im Regler begrenzt. Bei Gleichlauf werden die Frames direkt übergeben. Die kubische Interpolation bei Taktversatz benötigt echte Folgesamples. Bei langsamer Quelle bleibt dafür eine kleine Reserve in der Software.

Kurze Anforderungen dürfen teilweise erfüllt werden. Ein bereits leerer Gerätepuffer wird vor Ort neu befüllt. Die Ausgabe kann über 10 ms einblenden. Bei wirklich fehlenden Daten wird der verfügbare Rest, soweit möglich, über bis zu 4 ms abgesenkt. Dann folgen begrenzte Stilleblöcke bis mindestens 20 ms neue Daten bereitliegen. Verlorene Zeit und vom Gerät verworfene Samples lassen sich nicht rekonstruieren. Starke Überlastung, ungültige Samples, volle Ringpuffer, Geräteverlust und anhaltende COM-Fehler können weiterhin zu Stille oder einem vollständigen Wiederanlauf führen. Nach drei kurz aufeinanderfolgenden Fehlern ist bei gleicher Route „Neu prüfen“ erforderlich.

## Filter, Profile und Anzeigen

- Die Filterkette beginnt leer mit 0 dB Vorverstärkung, 0 dB zusätzlicher Lautstärke und eingeschaltetem Schutz. Bei sehr hohen Spitzen kann der Schutz auch ohne Filter eingreifen. Die App unterstützt bis zu 64 Bänder je Profil und 128 Profile. Ein neues Band startet als neutraler Peaking-EQ. Alle Werte bleiben editierbar.
- Peaking EQ, Low Shelf und High Shelf unterstützen Gain. Low Pass, High Pass, Notch und Band Pass haben keinen separaten Gain. Der Bandpass hat bei seiner Mittenfrequenz 0 dB. Frequenzen von 1 bis 95.000 Hz müssen unter der halben Verarbeitungsrate liegen. Aktive Filter außerhalb dieser Grenze verhindern die Verarbeitung. Der Editor zeigt solche Werte rot an. Ohne bekannte Geräte verwendet die Vorschau 192 kHz als Rechenbasis.
- Gain von −48 bis +48 dB, Q von 0,05 bis 100, Preamp von −60 bis +30 dB, Lautstärke von −80 bis 0 dB. Extreme Kombinationen können die Schutzabschaltung auslösen. Positive Anhebungen mit negativem Preamp ausgleichen. Vor einem Profilwechsel oder Import leise stellen.
- „Alle umgehen“ umgeht die Filter im Profil. „EQ aus“ umgeht zusätzlich den Preamp. Lautstärke, Stummschaltung und Schutz bleiben unabhängig. Die blaue Kurve zeigt den ausgewählten Einzelentwurf, auch bei deaktiviertem Band. Die Gesamtkurve umfasst Filter und Preamp. Der optionale Analyzer zeigt das gemittelte Stereosignal nach der Verarbeitung, mit Hann-Fenster und 16.384 Punkten von −96 bis 0 dBFS. Die Pegelanzeigen zeigen die digitalen Kanalspitzen vor dem Windows-Ausgangsmischer. Im Tray ruht die Grafik.
- Der Verlauf umfasst bis zu 100 Änderungen im aktuellen Profil. Profilwechsel und die Verwaltung der Profile setzen den Verlauf zurück. Einstellungen werden nach kurzer Verzögerung gespeichert. Beim harten Prozessabbruch können die jüngsten Änderungen fehlen.
- Der APO-Textimport unterstützt Preamp und nummerierte oder unnummerierte ON/OFF-Filter mit Fc in Hz, Gain in dB bei verstärkenden Typen und Q. Unterstützt sind PK, LSC, HSC, LPQ, HPQ, NO und BP sowie einfache Aliase wie LS, HS, LP und HP. Bei ausgelassenem optionalem Q gilt ungefähr 0,707. Die Datei darf höchstens 256 KiB groß sein. Keine Includes, gerätespezifischen Befehle, Kanalmatrix, Steilheits- oder BW-Angaben. Import erzeugt ein neues Profil. Export schreibt Preamp, einzelne Filter und deren Schaltzustände. Vergleichsschalter, Lautstärke und Schutz werden nicht exportiert. Bei Shelves mit Q ist ein aktuelles Equalizer APO erforderlich. Die Kompatibilität wurde per Text-Rundlauf geprüft. Ein separater Test in Equalizer APO steht aus.

## Formate und Schutz

Beide Windows-Mischer müssen Stereo-Float32 mit 44,1, 48, 96 oder 192 kHz liefern. Der verfügbare Hardwaremodus ist davon getrennt. Intern laufen die Biquads mit doppelter Genauigkeit. Die Anwendung übernimmt die Mischrate des Quell-Ausgangs und fordert nur bei abweichender Zielrate eine WASAPI-Konvertierung am Renderer an. Der Prozessabgriff kann selbst eine Windows-Konvertierung erfordern. Aus einem 192-kHz-Mix lässt sich die native Abtastrate des Inhalts nicht ableiten.

Der Signalweg zeigt bei aktivem Eingang die Rate und das Stereo-Float32-Format des erfolgreich initialisierten Prozess-Loopbacks. Die PCM-Datenrate ergibt sich aus der Abtastrate × 2 Kanäle × 32 Bit. Bei 192.000 Hz sind das 12.288 kbit/s. Die Anzeige beschreibt keine Codec-Bitrate oder Originalqualität. Die Ausgangszeile zeigt separat das Windows-Mischformat des Wiedergabeausgangs. Die letzte von Windows oder einem DAC vorgenommene Hardwarekonvertierung ist nicht messbar. Bei Pause, Verbindungsverlust oder nach 350 ms ohne erkannten Eingangspegel blendet die Oberfläche die Formate aus.

Beim Start wird über 500 ms eingeblendet. Bei Änderungen wird eine zweite Filterbank mit bis zu 2.048 zurückliegenden Frames vorbereitet und 40 ms überblendet. Der optionale gemeinsame Stereo-Spitzenbegrenzer arbeitet bei −0,5 dBFS mit etwa 150 ms Erholung. Eine letzte harte Begrenzung auf den digitalen Wertebereich bleibt aktiv. Das ist kein True-Peak-Limiter und keine Begrenzung des tatsächlichen Schalldrucks. Lange Verzögerungen des Betriebssystems oder des Treibers können hörbar bleiben.

## Daten und Entfernung

SignalEQ speichert Profile, EQ-Einstellungen, Quell-App und Gerätezuordnung in %LOCALAPPDATA%\SignalEQ\profile.speq. Änderungen werden über eine temporäre Datei im selben Ordner gespeichert.

Beim normalen Start übernimmt SignalEQ die bekannte Profildatei und die beiden Diagnoselogs aus %LOCALAPPDATA%\SpotifyEQ. Bereits vorhandene Dateien im neuen Ordner haben Vorrang. Bei Namenskonflikten landet die bisherige Datei unter %LOCALAPPDATA%\SignalEQ\Altbestand, gegebenenfalls mit einer laufenden Nummer. Sonstige Dateien bleiben am bisherigen Ort. Die übernommenen Dateien werden nicht umgeschrieben. SignalEQ entfernt die alten Ordner nur, wenn sie leer sind.

Im Testmodus liest SignalEQ bei Bedarf das alte Profil am bisherigen Ort. Es verschiebt keine Dateien. Neue Diagnoseeinträge landen auch im Testmodus im neuen Ordner.

„Mit Windows starten“ verwaltet den Eintrag SignalEQ unter HKCU\Software\Microsoft\Windows\CurrentVersion\Run. „Minimiert im Tray starten“ wählt zwischen --tray und --startup. Bei einem manuellen Start erscheint das Fenster. Windows kann Autostart über eigene Einstellungen blockieren. Eine zweite Instanz öffnet das vorhandene Fenster. Der alte Eintrag SpotifyEQ.Realtek wird nur nach Bestätigung beim manuellen Start umgestellt. Unbekannte oder widersprüchliche Einträge bleiben unangetastet. Eine abgelehnte Übernahme öffnet den Testmodus. `SignalEQ.exe --test` überspringt Rückfragen und lässt Profile, Gerätezuordnungen und Autostart unverändert. Ein ausdrücklich gewählter APO-Export schreibt die ausgewählte Datei.

Neue Logeinträge sind unabhängig von der Oberfläche immer auf Englisch. Das lokale Protokoll liegt in `%LOCALAPPDATA%\SignalEQ\Diagnose`. Der Hintergrundschreiber wechselt bei 512 KiB von `Diagnose.log` zu `Diagnose-vorher.log`. Zeitstempel, Betriebszustände und technische Zahlen können Rückschlüsse auf Wiedergabezeiten erlauben. Das Protokoll enthält weder Musik noch Titel, Konto- oder Profilnamen. Mit „Aussetzer markieren“ im Tray lässt sich eine Beobachtung zuordnen.

`SignalEQ.exe --remove` entfernt nach einer Bestätigung den zum eigenen Pfad passenden Autostartwert, das Profilarchiv, die Spracheinstellung und beide lokalen Diagnoselogs. Sicherungen im Ordner Altbestand bleiben erhalten. Ordner werden nur entfernt, wenn sie leer sind. Die gespeicherte Windows-Ausgabe der Quell-App bleibt unter Kontrolle von Windows.

## Aus dem Quellpaket bauen und testen

Unter Linux mit Bash und Zig 0.14.1 im Projektordner ausführen. Die ImGui-Quellen mit Win32- und DX11-Backend sind enthalten. Bibliothekslizenzen stehen in `licenses`. Der Windows-Build verwendet die Windows-Schriften Segoe UI. Die Offline-Tests brauchen g++ mit C++17 und für die Oberflächenprüfung die Debian-Schriften aus `fonts-open-sans`. Ohne diese Schriften die Variable `SKIP_GUI=1` setzen.

```bash
ZIG=/pfad/zu/zig bash build.sh
bash tests/run.sh
SKIP_GUI=1 SANITIZE=1 bash tests/run.sh
bash tests/sanitize_threads.sh
bash tests/check.sh 3601
```

Der letzte Befehl prüft die Taktregelung unter Last, die beschleunigte Signalstunde und zuletzt mindestens 3.601 Sekunden mit einem simulierten, in Echtzeit getakteten Gerät. Die separaten Linux-Tests öffnen keine Audioausgänge. Der Windows-Build enthält keine Testgeneratoren.

## Dokumentation der Schnittstellen

- [Microsofts Beispiel zum Anwendungs-Loopback](https://learn.microsoft.com/en-us/samples/microsoft/windows-classic-samples/applicationloopbackaudio-sample/) und [Auswahl eines Prozessbaums](https://learn.microsoft.com/en-us/windows/win32/api/audioclientactivationparams/ne-audioclientactivationparams-process_loopback_mode)
- [Sitzungs- und Prozesszuordnung](https://learn.microsoft.com/en-us/windows/win32/api/audiopolicy/nf-audiopolicy-iaudiosessioncontrol2-getprocessid) und [WASAPI-Initialisierung](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-initialize)
- [Windows-Startprogramme für ein Benutzerkonto](https://learn.microsoft.com/en-us/windows/win32/setupapi/run-and-runonce-registry-keys)
- [Equalizer APO, Konfigurationsreferenz](https://sourceforge.net/p/equalizerapo/wiki/Configuration%20reference/)

SignalEQ wurde mit Unterstützung von OpenAI Codex entwickelt.
