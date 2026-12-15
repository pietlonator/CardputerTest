Photon USB-CDC Test fuer M5Stack Cardputer ADV
**Status:** Quellcode/Testprojekt. Noch nicht auf Hardware getestet. Die USB-Kompatibilitaet mit dem Photon-Roboter ist nicht nachgewiesen.
Zweck
Cardputer ADV arbeitet als USB-CDC-**Geraet**, nicht als USB-Host. Zeigt empfangene Bytes an; ENTER sendet `PING\n`. Keine Servosteuerung in dieser ersten Version.
Ohne lokale Arduino IDE kompilieren
1. Auf GitHub ein neues Repository anlegen.
2. Den Inhalt dieses Projektordners hochladen, inklusive `.github/workflows/build.yml` (versteckter Ordner).
3. Im Repository **Actions** > **Cardputer ADV firmware bauen** > **Run workflow**.
4. Nach erfolgreichem Build unter **Artifacts** `PhotonUSB-CardputerADV` herunterladen und entpacken.
5. `firmware.bin` in `PhotonUSB-CardputerADV.bin` umbenennen und auf die microSD-Karte kopieren.
6. Im bmorcelli Launcher unter **SD** die BIN auswaehlen und installieren. Die App-Partition muss zur BIN passen. Vorher Launcher-Konfiguration sichern.
Test
- Zuerst Cardputer per USB-C-Datenkabel an Windows-PC anschliessen: Ein USB-CDC/COM-Port sollte erscheinen (Windows kann ihn erst nach dem Start der Firmware erkennen).
- Anschliessend Photon ueber ein geeignetes **Micro-USB-OTG-Kabel am Photon** und USB-Datenkabel an Cardputer anschliessen.
- Im Photon-Programm `send_data_to_usb("HALLO")` verwenden, falls die entsprechende Funktion verfuegbar ist.
- Anzeige beobachten. ENTER sendet `PING` mit Zeilenumbruch.
Grenzen
- Photon-Protokoll und USB-Rollen sind nicht zweifelsfrei dokumentiert. CDC-ACM ist eine Arbeitshypothese.
- `USB: offen` ist nur ein Hinweis auf CDC-Verbindungsstatus; keine Garantie, dass Photon Nutzdaten sendet.
- Firmware wurde hier nicht kompiliert oder auf echter Hardware getestet. Falls GitHub Actions scheitert, Build-Log pruefen.
- USB-C kann waehrend des Device-Betriebs als Stromversorgung dienen. Ob der Photon den Cardputer speist, ist ungeklaert.
- Nicht die 5-V-Ausgaenge von Photon und Cardputer direkt verbinden.
