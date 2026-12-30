# PicoKeys · Lokaler Browser-Test

[English below](#english)

Du brauchst Python 3.11 oder neuer und einen aktuellen Browser mit WebAuthn, zum Beispiel Edge oder Chrome. Für die Seite brauchst du keine zusätzlichen Pakete und kein Onlinekonto.

1. Wähle **Passkey lokal testen** in der aktualisierten App oder öffne **Start.cmd** im Ordner `webtest`. Lass das Konsolenfenster geöffnet. Die Standardadresse ist [http://localhost:8765/](http://localhost:8765/).
2. Beim ersten Start stecke den Pico ein, klicke **Passkey erstellen** und wähle in Windows **Sicherheitsschlüssel**. Gib deine vorhandene Schlüssel-PIN ausschließlich im Windows-Sicherheitsdialog ein. Bestätige mit BOOTSEL, wenn die LED blinkt. Wenn die alte Testseite bereits geschlossen wurde, wiederhole diese Registrierung einmal.
3. Wähle **Anmeldung testen** und bestätige wie zuvor. Du kannst den Pico abziehen und später wieder einstecken. Öffne den Test im selben Browserprofil mit derselben Adresse. Die Anmeldung ist direkt verfügbar, wenn die Prüfdaten hinterlegt sind. Die Seite prüft die Signatur mit dem öffentlichen Schlüssel aus Schritt 2.
4. Schließe den Tab und das Konsolenfenster, um den Test zu beenden.

Der Test legt einen echten, auffindbaren Passkey für **Pico-Webtest** auf `localhost` an. Er bleibt auf dem Sicherheitsschlüssel und kann beim nächsten Durchlauf mit demselben Gerät ersetzt werden. Verwende ein Testgerät. Die Seite kann das Fabrikat nicht nachweisen.

Der Browser speichert genau eine Testkennung und den zugehörigen öffentlichen Schlüssel unter `picokeys.webtest.v1` im lokalen Webspeicher. **Auf diesem PC vergessen** entfernt nach Bestätigung nur diesen Eintrag im aktuellen Browserprofil. Die Seite speichert weder PIN noch privaten Schlüssel. Das Vergessen ändert nichts am Pico. Im privaten Modus, bei gesperrtem Speicher oder nach Löschen der Websitedaten können diese Prüfdaten beim nächsten Start fehlen. Eine graue Anmeldeschaltfläche ist keine Aufforderung, eine neue PIN festzulegen.

Der Server lauscht nur auf `127.0.0.1` und liefert vier statische Dateien aus. Der Test sendet keine Anmeldedaten an einen Dienst. Andere lokale Webseiten können dieselbe WebAuthn-Domäne `localhost` nutzen. Bestätige nur eigene Anfragen.

## English

You need Python 3.11 or later and a current WebAuthn browser such as Edge or Chrome. No additional packages or online account are needed.

1. Select **Passkey lokal testen** in the updated Windows app or open **Start.cmd** in the `webtest` folder. Keep the console window open. The default address is [http://localhost:8765/](http://localhost:8765/). Choose **English** at the top.
2. On first use, connect your Pico, select **Create passkey** and choose **Security key** in Windows. Enter your existing key PIN only in the Windows Security dialog. Press and release BOOTSEL when the LED flashes. If you have closed the previous version of the test, register once more.
3. Choose **Test sign-in** and confirm again. You can unplug the Pico, reconnect it later and open the same address in the same browser profile. Sign-in is available immediately if the browser has a saved record. A successful result means the signature matches the public key from step 2.
4. Close the tab and the console window to stop the test.

This creates a real, discoverable **Pico-Webtest** passkey for `localhost`. It stays on the security key. Registering again with the same device may replace the entry. Use a test device. The page cannot certify the hardware model.

The browser stores one test credential ID and its public key under `picokeys.webtest.v1` in local storage. **Forget on this PC** asks for confirmation and removes only this entry in the current browser profile. The page never stores a PIN or private key. Forgetting the record leaves the Pico unchanged. Private browsing, blocked storage or clearing site data can prevent the browser from restoring the record. A disabled sign-in button does not mean you need to set a new PIN.

The server listens only on `127.0.0.1` and serves four static files. No authentication data is sent to a service. Other local sites can share the `localhost` WebAuthn domain. Approve only requests you initiated.

## Tests

Run from the repository root with Python 3.11+ and Node.js 24.

```powershell
python -B -m unittest discover -s webtest/tests -p "test_*.py"
node --test webtest/tests/*.mjs
```

[AGPL-3.0-only](../LICENSE)
