#pragma once
#include <string>
#include <string_view>

namespace eq {
// Only the UI thread reads the active language. The log writer always
// calls englishMessage directly and never reads the UI preference.
enum class Language { english, german };
inline Language language=Language::english;
inline const char* languageCode(Language choice){
    return choice==Language::english?"en":"de";
}
template<class Char>
inline const Char* tr(const Char* de,const Char* en){
    return language==Language::english?en:de;
}

// Map internal statuses and exceptions at the display and logging boundaries.
// Preserve technical details such as HRESULTs and APO line numbers.
inline std::string englishMessage(std::string_view message){
    using namespace std::literals;
    constexpr auto check="Geräte prüfen · "sv, retry=" · Neu prüfen"sv;
    if(message.substr(0,check.size())==check)
        return "Check devices · "+englishMessage(message.substr(check.size()));
    if(message.size()>=retry.size() && message.substr(message.size()-retry.size())==retry)
        return englishMessage(message.substr(0,message.size()-retry.size()))+" · Retry";
    if(message.substr(0,6)=="Zeile "){
        auto end=message.find(": ");
        if(end!=message.npos)
            return "Line "+std::string(message.substr(6,end-6))+": "+englishMessage(message.substr(end+2));
    }
    auto end=message.find(" (HRESULT ");
    auto key=message.substr(0,end);
    static constexpr struct { std::string_view de,en; } messages[]={
        {"Warte auf Quell-App","Waiting for the source app"},
        {"Warte auf Wiedergabe","Waiting for playback"},
        {"Wiedergabe pausiert","Playback paused"},
        {"Signal aktiv","Signal active"},
        {"Kein Eingangssignal","No input signal"},
        {"Eingangssignal wird geprüft","Checking the input signal"},
        {"Quell-App und Ausgänge in den Einstellungen wählen","Choose a source app and two outputs in Settings"},
        {"Audiositzung nicht eindeutig zuordenbar","Could not identify the audio session"},
        {"Quell-Ausgang belegt · keine neue App-Zuordnung","Source output in use · App routing unchanged"},
        {"Keine eindeutige Prozessgruppe","Could not identify a unique process group"},
        {"Quell-App gewechselt","Source app changed"},
        {"App-Ausgang zugewiesen · warte auf Bestätigung durch Windows","App output assigned · Waiting for Windows to confirm"},
        {"Quell-App auf anderem Ausgang · App neu starten oder App-Zuordnung in Windows prüfen","App on another output · Restart the app or check its output in Windows"},
        {"Audiositzung der Quell-App nicht eindeutig zuordenbar.","Could not identify the source app's audio session."},
        {"Quell-Ausgang bereits belegt. Freien Anschluss wählen.","Source output in use. Choose a free output."},
        {"Nur einen unhörbaren Quell-Ausgang verwenden.","Use an inaudible source output."},
        {"Ungültige Quell-App oder Gerätekennung","Invalid source app or device ID"},
        {"Beide Ausgänge auswählen.","Select both outputs."},
        {"Quell- und Wiedergabeausgang müssen verschieden sein.","Source and playback outputs must be different."},
        {"Gerätezuordnung ungültig","Invalid device assignment"},
        {"Ausgang nicht verfügbar. Geräte prüfen.","Output unavailable. Check devices."},
        {"Quell-Ausgang darf kein Windows-Standardgerät sein.","The source output cannot be a Windows default device."},
        {"Prozessliste","Process list"},
        {"Prozesse","Processes"},
        {"Prozessliste unvollständig","Incomplete process list"},
        {"Sitzungsliste während der Prüfung geändert","Session list changed during the check"},
        {"Sitzungen lesen","Read sessions"},
        {"Sitzungsanzahl","Session count"},
        {"Sitzung","Session"},
        {"Sitzungszustand","Session state"},
        {"Sitzungstyp","Session type"},
        {"Kanalzahl der Quelle","Source channel count"},
        {"Quellpegel","Source level"},
        {"Quellpegel lesen","Read source level"},
        {"Quellpegel setzen","Set source level"},
        {"Quellpegel nicht übernommen","Source level was not applied"},
        {"Sitzungsprozess","Session process"},
        {"Geräte suchen","Find devices"},
        {"Sitzungskennung","Session ID"},
        {"Leere Sitzungskennung","Empty session ID"},
        {"Endpunkt-ID","Endpoint ID"},
        {"Eingangsformat gewechselt","Input format changed"},
        {"Eingangsereignis","Input event"},
        {"Eingang überfüllt","Input overflow"},
        {"DSP-Ereignis","DSP event"},
        {"Ausgang überfüllt","Output overflow"},
        {"Ausgangsformat gewechselt","Output format changed"},
        {"Render-Ereignis","Render event"},
        {"Zeitlimit der Routenprüfung","Routing check timed out"},
        {"Audioverarbeitung fehlgeschlagen","Audio processing failed"},
        {"Quellprozess gewechselt","Source process changed"},
        {"Keine aktive App-Sitzung","No active app session"},
        {"Geräteauswahl geändert","Device selection changed"},
        {"Standardausgang","Default output"},
        {"Geraete-ID","Device ID"},
        {"Kein Wiedergabeendpunkt","No playback endpoint"},
        {"Endpunkttyp","Endpoint type"},
        {"Geräterichtung","Device direction"},
        {"Geräte-ID","Device ID"},
        {"Kein gültiger Wiedergabeausgang","Invalid playback output"},
        {"Der EQ braucht Stereo-Float32-Mix mit 44.1/48/96/192 kHz","The EQ requires a stereo Float32 mix at 44.1, 48, 96 or 192 kHz"},
        {"Sitzungs-ID","Session ID"},
        {"Render-Initialisierung","Initialize audio rendering"},
        {"Render-Puffer","Render buffer"},
        {"Ungewoehnliche Render-Pufferlaenge","Unexpected render buffer length"},
        {"Render-Pufferstand","Render buffer level"},
        {"Render-Pufferstand fehlerhaft","Invalid render buffer level"},
        {"Render-Laenge","Render length"},
        {"Freigabe erloschen","Authorization expired"},
        {"Text ist nicht UTF-8","Text is not UTF-8"},
        {"Geraetekennung","Device identifier"},
        {"Geraeteeigenschaften","Device properties"},
        {"Eine Standardrolle wurde extern geändert","A default device was changed externally"},
        {"Gerät prüfen","Check device"},
        {"Ausgang nicht mehr verfügbar","Output no longer available"},
        {"Zwei verschiedene Ausgänge wählen.","Choose two different outputs."},
        {"Quell-Ausgang ist Windows-Standardgerät.","The source output is a Windows default device."},
        {"Geräteliste","Device list"},
        {"Gerätezahl","Device count"},
        {"Audioendpunkt","Audio endpoint"},
        {"Benachrichtigungen","Notifications"},
        {"Geräteüberwachung","Device monitoring"},
        {"Neue Sitzungen abonnieren","Subscribe to new sessions"},
        {"Sitzungen beobachten","Monitor sessions"},
        {"Sitzungsbenachrichtigungen starten","Start session notifications"},
        {"Sitzungsüberwachung","Session monitoring"},
        {"Sitzungszustand beim Wechsel","Session state on change"},
        {"Prozessauswahl ungueltig","Invalid process selection"},
        {"Prozess-Loopback anfordern","Request process loopback"},
        {"Timeout der Prozessaktivierung","Process activation timed out"},
        {"Prozess-Loopback aktivieren","Activate process loopback"},
        {"Prozess-Loopback initialisieren","Initialize process loopback"},
        {"Capture-Ereignis","Capture event"},
        {"Capture-Paket ohne Daten","Empty capture packet"},
        {"Windows-Text","Windows string"},
        {"App-Auswahl","App selection"},
        {"App-Zuordnung lesen","Read app routing"},
        {"App-Ausgang setzen","Set app output"},
        {"Ungueltige Zahl","Invalid number"},
        {"APO-Datei muss kleiner als 256 KiB und UTF-8 sein","Use a UTF-8 APO file up to 256 KiB"},
        {"Doppelpunkt fehlt","Missing colon"},
        {"Mehrere Preamp-Zeilen","Multiple preamp lines"},
        {"Preamp ungueltig","Invalid preamp"},
        {"Nur parametrische Filter und Preamp werden unterstuetzt","Only parametric filters and preamp are supported"},
        {"ON/OFF fehlt","Missing ON/OFF"},
        {"Unbekannter Filtertyp","Unknown filter type"},
        {"Fc fehlt oder nicht unterstuetzte Flankensteilheit","Missing Fc or unsupported slope"},
        {"Hz fehlt","Missing Hz"},
        {"Gain fehlt","Missing gain"},
        {"dB fehlt","Missing dB"},
        {"Nur Q als Breitenangabe unterstuetzt","Only Q is supported for bandwidth"},
        {"Q fehlt","Missing Q"},
        {"Weitere Filterparameter","Unexpected filter parameters"},
        {"Mehr als 64 Filter","More than 64 filters"},
        {"Keine Filterdaten","No filter data"},
        {"Profilname fehlt oder zu lang","Profile name missing or too long"},
        {"Profilname enthaelt Steuerzeichen","Profile name contains control characters"},
        {"Name ist schon vergeben","Name already in use"},
        {"Maximal 128 Profile","Maximum of 128 profiles"},
        {"Mindestens ein Profil erforderlich","At least one profile is required"},
        {"Profilarchiv ungueltig","Invalid profile archive"},
        {"Profilkopf ungueltig","Invalid profile header"},
        {"Filter unvollstaendig","Incomplete filter"},
        {"Unbekannte Daten","Unknown data"},
        {"Filterwert ausserhalb des Bereichs","Filter value out of range"},
        {"Anzahl oder Vorpegel ungueltig","Invalid filter count or preamp level"},
        {"Lautstaerke ungueltig","Invalid volume"},
        {"Filterfrequenz erreicht Nyquist-Grenze","Filter frequency reaches the Nyquist limit"},
        {"Instabiler Filter","Unstable filter"},
        {"DSP-Schutz: zu hohe Verstaerkung","DSP protection · Excessive gain"},
        {"Unbekannte Rate","Unknown sample rate"},
        {"Ungueltige Eingangsdaten","Invalid input data"},
        {"Eingangspuffer voll","Input buffer full"},
        {"Eingangspuffer leer","Input buffer empty"},
        {"FIFO voll","FIFO full"},
        {"Ungültige Puffergröße","Invalid buffer size"},
        {"Ungültiger Pufferstand","Invalid buffer level"},
        {"Autostart nicht eindeutig zuordenbar. Einträge bleiben erhalten. Testmodus aktiv.","Ambiguous startup entries. Entries left unchanged. Test mode enabled."},
        {"Autostart wurde zwischenzeitlich geändert. SignalEQ neu öffnen.","Startup settings changed. Restart SignalEQ."},
        {"Neuer Autostartpfad konnte nicht bestätigt werden.","Could not verify the new startup path."},
        {"Lokale SignalEQ-Daten nicht lesbar.","Cannot read local SignalEQ data."},
        {"Unerwarteter Dateityp oder Verknüpfung im lokalen Datenordner.","Unexpected file type or link in the local data folder."},
        {"Übernahme der lokalen Daten fehlgeschlagen. Alte Version schließen und erneut starten.","Data migration failed. Close the old copy and try again."},
        {"Lokaler App-Ordner fehlt","Local app folder missing"},
        {"Programmpfad lesen","Read application path"},
        {"Datei öffnen","Open file"},
        {"Dateigröße lesen","Read file size"},
        {"Datei ist leer oder zu groß","File is empty or too large"},
        {"Datei lesen","Read file"},
        {"Temporäre Datei erstellen","Create temporary file"},
        {"Datei schreiben","Write file"},
        {"Datei sichern","Flush file"},
        {"Datei übernehmen","Replace file"},
        {"Bitte als .txt speichern","Please save as a .txt file"},
        {"Dateiauswahl fehlgeschlagen","File selection failed"},
        {"Autostart nicht eindeutig lesbar.","Could not read the startup entry."},
        {"SignalEQ.exe für den Windows-Start verwenden. Pfad eventuell zu lang.","Use SignalEQ.exe for startup. The path may be too long."},
        {"Autostart konnte nicht gespeichert werden","Could not save startup settings"},
        {"Alter Autostart konnte nicht entfernt werden","Could not remove the old startup entry"},
        {"Autostart konnte nicht entfernt werden","Could not remove the startup entry"},
        {"Autostart konnte nicht bestätigt werden","Could not verify the startup entry"},
        {"Autostartpfad geändert. SignalEQ neu starten.","Startup path changed. Restart SignalEQ."},
        {"Einstellungen unvollständig","Incomplete settings"},
        {"Profilordner anlegen","Create profile folder"},
        {"Profilarchiv konnte nicht entfernt werden","Could not remove the profile archive"},
        {"Log konnte nicht entfernt werden","Could not remove the log"},
        {"Spracheinstellung konnte nicht entfernt werden","Could not remove the language setting"},
        {"Logordner konnte nicht geöffnet werden.","Could not open the log folder."},
        {"Fenstergröße","Window size"},
        {"Grafikoberfläche initialisieren","Initialize graphics"},
        {"Grafikpuffer anpassen","Resize graphics buffer"},
        {"Grafikpuffer","Graphics buffer"},
        {"Zeichenfläche","Render target"},
        {"Fenster darstellen","Display window"},
        {"Fensterklasse","Window class"},
        {"Bildschirm","Display"},
        {"Bildschirm zu klein","Display too small"},
        {"Fenster erstellen","Create window"},
        {"Windows-Ordner","Windows folder"},
        {"Win32-Oberfläche","Win32 interface"},
        {"Programmsperre","Application lock"},
    };
    for(auto& entry:messages)if(entry.de==key){
        std::string result(entry.en);
        if(end!=message.npos)result+=message.substr(end);
        return result;
    }
    return std::string(message);
}
inline std::string displayMessage(std::string_view message){
    return language==Language::english?englishMessage(message):std::string(message);
}
} // namespace eq
