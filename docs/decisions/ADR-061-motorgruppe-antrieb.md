# ADR-061: Mehrere Antriebsmotoren je Seite als ein Motor

Status: angenommen (7. Dez 2026), Ticket D-31. Schnittstelle mit dem Advisor (Opus) abgestimmt.

## Kontext
Der Antrieb hat mehrere gekoppelte Motoren je Seite (F-09: vier). ADR-060 legte je Seite genau einen `ProsMotor` an.
Fällt einer aus, darf der Encoderwert der Seite nicht springen.

## Entscheidung
- `hal::MotorGroup` (hal/interface/motor_group.hpp) ist selbst ein `hal::Motor` mit festem Speicher (6 Plätze). Ohne
  PROS, damit die Ausfall-Logik auf dem Laptop getestet wird. Lokalisierung und `LocalizationDevices` bleiben unverändert.
  Verworfen: `pros::MotorGroup` (Verhalten bei Ausfall nicht testbar).
- Port-Tabelle: eine Zeile je Motor, „Antrieb L1…“ und „Antrieb R1…“. Die Zahl der Zeilen ist die Zahl der Motoren,
  keine zweite Konstante. Vorzeichen je Zeile.
- Alle Motoren einer Seite oder keiner: Lücke, offener Port oder falsche Art lassen die Seite weg. Ein `static_assert`
  je Roboter verlangt gleich viele Zeilen links und rechts.
- Encoder: aufsummiertes Mittel der Wegstücke aller Motoren, die jetzt und beim vorigen Lesen gültig waren (erkannt und
  Position endlich). Verworfen: Mittel der absoluten Positionen (Sprung, wenn ein Motor ausfällt oder mit Encoder 0
  zurückkommt).
- `connected()` bei mindestens einem gültigen Motor: die Odometrie läuft mit den übrigen weiter. `healthy_count()` zeigt
  den Ausfall. `set_voltage_v()` und `stop()` gehen immer an alle.
- Tempo: Mittel. Temperatur und Strom: Höchstwert, damit Schwellen für einen Motor weiter passen.

## Folgen
- Ersetzt in ADR-060 „die beiden Antriebsmotoren“: `RobotSensors` besitzt alle Antriebsmotoren und je Seite eine Gruppe;
  das Fahr-Ticket (D-33) steuert über diese Gruppen.
- Ein Motor, der zwischen zwei Takten unbemerkt neu startet, verschiebt den Wert einmalig um seinen Anteil.
- Den Ausfall eines einzelnen Motors zeigt noch keine Anzeige: dafür müssen die Motoren einzeln in den HealthMonitor.
- In den HealthMonitor gehören die einzelnen `ProsMotor`, nie die Gruppe: deren `connected()` und `position_deg()`
  ändern den Zustand, ein zweiter Task wäre ein Data Race mit dem Steuer-Task.
- Nicht auf Hardware geprüft: Verhalten von `is_installed()` und `get_position()` beim Ziehen eines Motorkabels.

## Nachtrag F-19 (7. Dez 2026): Antriebsmotoren im HealthMonitor
- `lib/util/health_drive.hpp` meldet jeden Motor beider Gruppen einzeln an (`MotorGroup::member()`), nie die Gruppe. Namen `L1..L6` / `R1..R6`, kurz wegen der Controller-Zeile.
- Platz im Monitor: `health_motor_capacity` (voller Antrieb plus 4 Mechanismen) statt 8; `add_motor()` ist `[[nodiscard]]`, eine Ablehnung steht auf dem Display.
- Angelegt, und damit überwacht, werden die Motoren erst, wenn `config::drive_motor` vollständig ist (Bremsmodus; D-33).
