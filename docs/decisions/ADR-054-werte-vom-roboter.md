# ADR-054: Werte vom echten Roboter in die Simulation (eine Quelle je Wert, „quelle“ je gemessenem Schlüssel)

Status: angenommen (6. Dez 2026), Ticket D-23. Rat des Advisors (Opus): Tracking-Räder nicht aus einem Stillstand schätzen,
sondern aus Kalibrierfahrten mit Maßband; `quelle` muss sagen, welche Schlüssel gemessen sind; sim_params.json per Text
ersetzen statt neu schreiben; Distanz-Sigma als begründete Lücke an D-21; kein numpy (kein neues Paket).

## Kontext
Was am Roboter getunt oder gemessen wird, soll ohne Abschreiben in die Simulation kommen. Bisher standen in
sim/sim_params.json nur Schätzungen; Reglerwerte wurden von Hand nach config/ übertragen (ADR-020, D-07).

## Entscheidung
- **Wohin welcher Wert gehört:** Reglerwerte (PID, Profilgrenzen, Fusions- und Filterparameter) → `config/<roboter>.hpp`; die
  Simulation liest config/ (A-04, D-16, D-20). Modellwerte (Rauschen, Drift, Aussetzer) → `sim/sim_params.json`,
  `roboter.<name>.sensoren`. `--gains` (SIM-52) bleibt nur für Sweeps.
- **Werkzeug** `tools/tuning_import.py` (nur Standardbibliothek):
  - `tuning`: Tuning-Datei der SD-Karte (ADR-020) → Diff an `lateral_pid`/`angular_pid`. Gleiche Prüfung wie der Roboter
    (ganz oder gar nicht), die Grenzen liest es aus der Tabelle in `lib/control/tuning.hpp`. Zahlen werden als Text übernommen.
  - `modell`: echte Logs (docs/log_format.md, Leser aus tools/log_plot.py) → Diff an sim_params.json.
    - Stillstand (`--still LOG --von --bis`, mindestens 20 s, x/y dürfen sich höchstens 0,5 in ändern): IMU-Drift = Betrag der
      Steigung von h_deg, IMU-Rauschen = Streuung um die Gerade; mit GPS im Log auch GPS-Streuung (x/y gemittelt, Heading
      kreisförmig) und Aussetzer-Anteil (Zeilen ohne gx).
    - Kalibrierfahrten (`--kalib LOG=WAHR_IN`, gerade, Länge mit Maßband): Skalierungsfehler = |Mittel(gemessen/wahr) − 1|;
      ab zwei Fahrten Rauschen je Takt = Streuung von (gemessen − wahr·Mittel)/√Takte. Das entspricht dem Sim-Modell
      (`OdometryModel`: konstanter Maßstab plus unabhängiges Rauschen je Takt). Gezählt werden nur die Takte im bewegten
      Abschnitt (echte Encoder rauschen nur in Bewegung); die Simulation rauscht auch im Stand und ist damit leicht pessimistisch.
    - Verweigert: Logs mit `ODO:FALLBACK` (irgendwo im Log; danach misst die Pose die Antriebsencoder bzw. ohne IMU) und
      Kalibrierfahrten mit GPS-Werten (die Fusion zieht die Pose zum GPS, D-20). Logs schreiben 3 Nachkommastellen; die
      Rundung (Streuung ≈ 0,0003) ist gegenüber den gemessenen Größen vernachlässigbar.
    - Werte gelten für Rauschskala 1.0 (realistic); Vorzeichen fallen weg (die Simulation zieht sie je Lauf zufällig).
  - Standard ist ein Diff; geschrieben wird nur mit `--apply`.
- **„quelle“ je Gruppe, Inhalt je Schlüssel:** `"gemessen <Datum>, <Ticket>: <gemessene Schlüssel>; Rest schaetzung"`. „Rest
  schaetzung“ fehlt nur, wenn alle Zahlen der Gruppe gemessen sind. So bleibt ein nicht gemessener Wert (z. B.
  `guete_verlust_pro_in_s`) erkennbar ein Platzhalter (CLAUDE.md). Fehlt `quelle` in der Gruppe, wird sie angehängt (der
  Sim-Loader liest gezielt und stört sich nicht daran).
- **Text ersetzen statt neu schreiben:** Nur die Zahlen der Zielschlüssel und die `quelle` ändern sich (drei gültige Stellen,
  ohne Exponent); der Rest der Datei bleibt Zeichen für Zeichen. Ein `json.dump` würde die ganze Datei umformatieren.

## Nicht bestimmbar (begründet)
- **Tracking-Rauschen aus einem Stillstand:** Das Sim-Modell rauscht auch im Stand, echte Encoder nicht. σ ≈ 0 als „gemessen“
  wäre schlechter als die Schätzung, deshalb nur aus Kalibrierfahrten.
- **Distanz-Sigma:** Log v1 hat keine Spalte für Distanzsensoren, sim_params.json kein Distanzmodell. Kommt mit D-21 (dort
  vermerkt: Spalte mit neuer Log-Version und Unterbefehl hier ergänzen).
- **`guete_verlust_pro_in_s`** (GPS-Güte bei Fahrt) und die Fusionswerte: bleiben Schätzung bzw. Reglerwerte in config/ (D-20).

## Folgen
- Messung und Import am echten Roboter: D-24 (Anleitung in docs/notes.md).
- Tests (`tools/test_tuning_import.py`) mit synthetischen Logs bekannter Werte, Toleranz etwa vier Standardfehler des Schätzers.
