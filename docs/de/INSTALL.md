# CoralFlower Hybrid auf dem FM-1 installieren

Du installierst auf eigenes Risiko. Diese Version wurde am 28. Dezember 2026 auf einem echten FM-1 mit einer kurzen Prüfung ausprobiert.

Du brauchst:

- die Datei `coralflower-hybrid-8.fwsc` von der Release-Seite
- ein FM-1 mit geladenem Akku
- einen Computer mit Chrome oder Edge
- ein USB-Datenkabel, das direkt am Computer angeschlossen ist und nicht über einen Hub

**Hinweis:** Die Webseiten in dieser Anleitung gehören zu anderen Projekten. Ihre Texte können sich ändern. Bitte frage diese Projekte nicht um Hilfe zu CoralFlower Hybrid.

## Bevor du installierst

1. Öffne <https://ficusficusov.github.io/CoralFlower/> in Chrome oder Edge.
2. Wenn auf dem FM-1 CoralFlower, ChoralRoot oder Felucca ist, öffne **Back up and restore** und klicke auf **Back up**.
3. Prüfe, ob die Sicherungsdatei auf deinem Computer ist.

**Hinweis:** Die Seite kann keine Sicherung deiner Klänge in der Firmware des Herstellers erstellen.

## Installieren

Finde zuerst heraus, welchen Weg du brauchst.

| Was jetzt auf dem FM-1 ist | Dein Weg |
|---|---|
| Die Firmware des Herstellers (M-VAVE), das normale CoralFlower, ChoralRoot, Felucca 1.0 oder neuer, Melodee | Weg A |
| RemoteFM1 | Weg B |
| Etwas anderes | Weg C |

### Weg A: mit der CoralFlower-Webseite

1. Schließe alle anderen Musikprogramme auf dem Computer.
2. Lade das FM-1 auf und schalte es ein.
3. Verbinde das FM-1 mit einem USB-Datenkabel mit dem Computer. Verwende keinen Hub.
4. Öffne <https://ficusficusov.github.io/CoralFlower/> in Chrome oder Edge.
5. Öffne **Another version, or a build of your own**. Das findest du im unteren Teil der Seite.
6. Klicke auf **Choose a .fwsc file**.
7. Wähle die Datei `coralflower-hybrid-8.fwsc` aus.
8. Prüfe, ob die Seite diesen Dateinamen zeigt. Wenn sie nur eine CoralFlower-Nummer wie 8.1 zeigt, wähle die Datei noch einmal aus.
9. Klicke in diesem Teil der Seite auf **Install on your FM-1**.
10. Erlaube MIDI, wenn der Browser danach fragt.
11. Warte, bis die Seite meldet, dass alles fertig ist und das FM-1 neu startet. Das dauert etwa eine Minute.
12. Prüfe, ob der Startbildschirm **CoralFlower Hybrid 8** zeigt.
13. Wenn du eine Sicherung gemacht hast, öffne **Back up and restore**, wähle die Sicherungsdatei aus und klicke auf **Restore**.

**Achtung:** Ziehe während der Schritte 9 bis 11 nicht das Kabel ab, schließe nicht die Seite und schalte das FM-1 nicht aus.

**Achtung:** Die große Schaltfläche oben auf der Seite installiert das neueste normale CoralFlower, wenn du keine Datei gewählt hast. Das ist eine andere Version, ohne die Katze, den Hund und das aufgenommene Klavier. Wenn das passiert, beginne noch einmal bei Schritt 5.

### Weg B: von RemoteFM1

1. Schließe alle anderen Musikprogramme auf dem Computer.
2. Schalte das FM-1 ein und verbinde es mit einem USB-Datenkabel mit dem Computer.
3. Öffne <https://remotefm1.com/installer/> in Chrome oder Edge.
4. Gehe zu **Install a package file from here**.
5. Wähle die Datei `coralflower-hybrid-8.fwsc` aus.
6. Klicke auf **Install this file**.
7. Warte, bis das FM-1 neu startet.
8. Prüfe, ob der Startbildschirm **CoralFlower Hybrid 8** zeigt.

### Weg C: von einer anderen Firmware

1. Kehre zur Firmware des Herstellers (Version V15) zurück. Nutze das Installationsprogramm oder die Anleitung der Firmware, die jetzt auf dem FM-1 ist. Die Datei `FM-1.fwsc` findest du auf <https://www.m-vave.com/download>.
2. Prüfe, ob das FM-1 mit der Firmware des Herstellers startet.
3. Führe die Schritte von Weg A aus.

## Wenn die Installation abbricht

1. Verbinde das Kabel erneut. Schalte das FM-1 nicht aus, wenn es noch an ist.
2. Starte die Installation noch einmal mit derselben Datei.
3. Wenn die Seite das FM-1 nicht findet, öffne **Device not found, or the install stopped?** auf der CoralFlower-Webseite. Folge den Schritten dort.

**Hinweis:** Wenn der Bildschirm schwarz bleibt und der Computer ein Laufwerk mit dem Namen **WL82 UBOOT1.00** zeigt, formatiere dieses Laufwerk nicht. Im selben Teil der Webseite steht, was zu tun ist.

## Wenn du die Firmware des Herstellers möchtest

1. Öffne <https://ficusficusov.github.io/CoralFlower/> in Chrome oder Edge.
2. Öffne **Return to the official firmware**.
3. Folge den Schritten dort. Die Seite erstellt zuerst eine Sicherung.

## Andere Firmware ohne Risiko ausprobieren

Es gibt viele andere kostenlose Firmwares für das FM-1. Du musst sie nicht installieren, um sie auszuprobieren. Nutze zuerst **RemoteFM1**.

### Im Browser, ohne das FM-1

1. Öffne <https://remotefm1.com> auf einem Computer in Chrome oder Edge.
2. Wähle eine Firmware aus.
3. Klicke auf **Play**.
4. Spiele mit der Maus oder mit der Computertastatur.

### Im Browser, mit diesem FM-1 als Instrument

CoralFlower Hybrid versteht RemoteFM1. Du musst nichts auf dem FM-1 installieren. Die Firmware läuft auf dem Computer, und das FM-1 ist ihre Tastatur und ihr Bildschirm. CoralFlower Hybrid bleibt auf dem FM-1.

1. Schließe alle anderen Musikprogramme auf dem Computer.
2. Schalte das FM-1 ein.
3. Verbinde das FM-1 mit einem USB-Datenkabel mit dem Computer. Verwende keinen Hub.
4. Öffne <https://remotefm1.com> in Chrome oder Edge.
5. Wähle eine Firmware aus.
6. Klicke auf **Connect FM-1**.
7. Erlaube MIDI, wenn der Browser danach fragt.
8. Prüfe, ob das FM-1 den Bildschirm der anderen Firmware zeigt.
9. Spiele auf dem FM-1. Der Ton kommt aus dem Computer.
10. Schließe die Browserseite, wenn du fertig bist.
11. Prüfe, ob das FM-1 wieder CoralFlower zeigt. Falls nicht, schalte es aus und wieder ein.

**Hinweis:** Das funktioniert nur mit dem USB-Kabel, nicht mit Bluetooth. Eine große Änderung des Bildes kann einen Moment dauern.

## Prüfen, ob eine Datei vollständig ist

Das brauchst du nur, wenn du dir bei einer Datei nicht sicher bist.

1. Öffne PowerShell unter Windows oder Terminal auf einem Mac.
2. Tippe unter Windows `Get-FileHash`, ein Leerzeichen und den Namen der Datei mit ihrem Ordner ein. Tippe auf einem Mac `shasum -a 256` anstelle von `Get-FileHash` ein.
3. Drücke Enter.
4. Prüfe, ob das Ergebnis diese Zahl ist. Große und kleine Buchstaben spielen keine Rolle.

```
fcdb85b63c25e0b41df82acb45b18753e818a83620a02fceab1a7fbff726d385
```
