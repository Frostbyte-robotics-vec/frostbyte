#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "doctest/doctest.h"
#include "sim/json.hpp"

using frostbyte::sim::Json;
using frostbyte::sim::load_json_file;

namespace {

Json field() { return load_json_file(std::string(FB_ROOT_DIR) + "/field/field.json"); }

const Json& find_id(const Json& list, const std::string& id) {
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i].at("id").as_string() == id)
            return list[i];
    FAIL("Punkt fehlt in field.json: " << id);
    return list[0];
}

double wrap_deg(double d) {
    d = std::fmod(d, 360.0);
    return d < 0 ? d + 360.0 : d;
}

}  // namespace

// Echte Messwerte (CAD 276-9250-000); Winkel der Goals sind Strategie und dürfen null bleiben; die Posen stehen in eigenen Tests (A-13).
TEST_CASE("field.json: Goals, Toggles und Loader haben x/y und liegen im Feld") {
    const Json f = field();
    const double half = f.at("feld_in").as_number() / 2.0;
    for (const char* key : {"goals", "toggles", "loader"}) {
        const Json& list = f.at(key);
        REQUIRE(list.size() > 0);
        for (std::size_t i = 0; i < list.size(); ++i) {
            const std::string id = list[i].at("id").as_string();
            INFO(id);
            REQUIRE_FALSE(list[i].at("x_in").is_null());
            REQUIRE_FALSE(list[i].at("y_in").is_null());
            CHECK(std::fabs(list[i].at("x_in").as_number()) <= half);
            CHECK(std::fabs(list[i].at("y_in").as_number()) <= half);
        }
    }
}

TEST_CASE("field.json: Toggles und Loader haben ihren Winkel") {
    const Json f = field();
    for (std::size_t i = 0; i < f.at("toggles").size(); ++i)
        CHECK_FALSE(f.at("toggles")[i].at("wand_deg").is_null());
    for (std::size_t i = 0; i < f.at("loader").size(); ++i)
        CHECK_FALSE(f.at("loader")[i].at("anfahrt_deg").is_null());
}

TEST_CASE("field.json: rot und blau sind punktsymmetrisch zur Feldmitte") {
    const Json f = field();
    const std::vector<std::pair<std::string, std::string>> goals = {{"RED_ALLIANCE_1", "BLUE_ALLIANCE_1"},
                                                                    {"RED_ALLIANCE_2", "BLUE_ALLIANCE_2"},
                                                                    {"NEUTRAL_R1", "NEUTRAL_B1"},
                                                                    {"NEUTRAL_R2", "NEUTRAL_B2"}};
    for (const auto& [r, b] : goals) {
        INFO(r << " / " << b);
        const Json& a = find_id(f.at("goals"), r);
        const Json& c = find_id(f.at("goals"), b);
        CHECK(a.at("x_in").as_number() == doctest::Approx(-c.at("x_in").as_number()).epsilon(1e-9));
        CHECK(a.at("y_in").as_number() == doctest::Approx(-c.at("y_in").as_number()).epsilon(1e-9));
    }
    const std::vector<std::pair<std::string, std::string>> toggles = {{"TOGGLE_RED_1", "TOGGLE_BLUE_1"},
                                                                      {"TOGGLE_RED_2", "TOGGLE_BLUE_2"}};
    for (const auto& [r, b] : toggles) {
        INFO(r << " / " << b);
        const Json& a = find_id(f.at("toggles"), r);
        const Json& c = find_id(f.at("toggles"), b);
        CHECK(a.at("x_in").as_number() == doctest::Approx(-c.at("x_in").as_number()).epsilon(1e-9));
        CHECK(a.at("y_in").as_number() == doctest::Approx(-c.at("y_in").as_number()).epsilon(1e-9));
        CHECK(wrap_deg(a.at("wand_deg").as_number() + 180.0) ==
              doctest::Approx(wrap_deg(c.at("wand_deg").as_number())));
    }
    // Loader: RED_n spiegelt sich punktsymmetrisch auf BLUE_n.
    const std::vector<std::pair<std::string, std::string>> loader = {{"LOADER_RED_1", "LOADER_BLUE_1"},
                                                                     {"LOADER_RED_2", "LOADER_BLUE_2"}};
    for (const auto& [r, b] : loader) {
        INFO(r << " / " << b);
        const Json& a = find_id(f.at("loader"), r);
        const Json& c = find_id(f.at("loader"), b);
        CHECK(a.at("x_in").as_number() == doctest::Approx(-c.at("x_in").as_number()).epsilon(1e-9));
        CHECK(a.at("y_in").as_number() == doctest::Approx(-c.at("y_in").as_number()).epsilon(1e-9));
        CHECK(wrap_deg(a.at("anfahrt_deg").as_number() + 180.0) ==
              doctest::Approx(wrap_deg(c.at("anfahrt_deg").as_number())));
    }
}

// A-15, Game Manual v2.1 Fig. Q-1 (S. 124): vier Dreiecke, getrennt durch die Diagonalen. Red 1 = links (-x), Red 2 = unten (-y),
// Blue 1 = rechts (+x), Blue 2 = oben (+y). Jedes Dreieck hat zwei Goals und einen Toggle an seiner Wand.
TEST_CASE("field.json: jedes Goal und jeder Toggle liegt im Dreieck seines Quadranten (Fig. Q-1)") {
    const Json f = field();
    const auto dreieck = [](double x, double y) -> std::string {
        if (std::fabs(x) >= std::fabs(y))
            return x < 0 ? "RED_1" : "BLUE_1";
        return y < 0 ? "RED_2" : "BLUE_2";
    };
    const Json& goals = f.at("goals");
    std::map<std::string, int> je_quadrant;
    for (std::size_t i = 0; i < goals.size(); ++i) {
        const std::string id = goals[i].at("id").as_string();
        if (id == "MIDFIELD")
            continue;
        INFO(id);
        const std::string q = goals[i].at("quadrant").as_string();
        CHECK(q == dreieck(goals[i].at("x_in").as_number(), goals[i].at("y_in").as_number()));
        ++je_quadrant[q];
    }
    for (const char* q : {"RED_1", "RED_2", "BLUE_1", "BLUE_2"}) {
        INFO(q);
        CHECK(je_quadrant[q] == 2);  // zwei Goals je Quadrant
    }
    const Json& toggles = f.at("toggles");
    for (std::size_t i = 0; i < toggles.size(); ++i) {
        INFO(toggles[i].at("id").as_string());
        CHECK(toggles[i].at("quadrant").as_string() ==
              dreieck(toggles[i].at("x_in").as_number(), toggles[i].at("y_in").as_number()));
    }
}

// Die vorplatzierten Pins im Head-to-Head-Aufbau (S. 109) stecken auf ihrem Goal: gleiche Mitte.
TEST_CASE("field.json: Pins mit auf_goal liegen auf der Mitte ihres Goals") {
    const Json f = field();
    const Json& pins = f.at("objekte_start").at("pins");
    int geprueft = 0;
    for (std::size_t i = 0; i < pins.size(); ++i) {
        if (pins[i].find("auf_goal") == nullptr)
            continue;
        INFO(pins[i].at("id").as_string());
        const Json& g = find_id(f.at("goals"), pins[i].at("auf_goal").as_string());
        CHECK(pins[i].at("x_in").as_number() == doctest::Approx(g.at("x_in").as_number()).epsilon(1e-9));
        CHECK(pins[i].at("y_in").as_number() == doctest::Approx(g.at("y_in").as_number()).epsilon(1e-9));
        ++geprueft;
    }
    CHECK(geprueft == 5);
}

TEST_CASE("field.json: Midfield-Goal liegt in der Feldmitte") {
    const Json f = field();
    const Json& m = find_id(f.at("goals"), "MIDFIELD");
    CHECK(m.at("x_in").as_number() == doctest::Approx(0.0));
    CHECK(m.at("y_in").as_number() == doctest::Approx(0.0));
}

TEST_CASE("field.json: Goal-Anfahrt zeigt von der nächsten Wand ins Feld, rot/blau um 180 Grad gedreht") {
    const Json f = field();
    const Json& goals = f.at("goals");
    // Nächste Wand: größerer Betrag von |x| bzw. |y|; die Anfahrtsrichtung zeigt von dort zur Feldmitte (Wand + 180).
    for (std::size_t i = 0; i < goals.size(); ++i) {
        const std::string id = goals[i].at("id").as_string();
        if (id == "MIDFIELD") {
            CHECK(goals[i].at("anfahrt_deg").is_null());
            continue;
        }
        INFO(id);
        REQUIRE_FALSE(goals[i].at("anfahrt_deg").is_null());
        const double x = goals[i].at("x_in").as_number();
        const double y = goals[i].at("y_in").as_number();
        const double wand = std::fabs(x) > std::fabs(y) ? (x < 0 ? 180.0 : 0.0) : (y < 0 ? 270.0 : 90.0);
        CHECK(wrap_deg(goals[i].at("anfahrt_deg").as_number()) == doctest::Approx(wrap_deg(wand + 180.0)));
    }
    const std::vector<std::pair<std::string, std::string>> paare = {{"RED_ALLIANCE_1", "BLUE_ALLIANCE_1"},
                                                                    {"RED_ALLIANCE_2", "BLUE_ALLIANCE_2"},
                                                                    {"NEUTRAL_R1", "NEUTRAL_B1"},
                                                                    {"NEUTRAL_R2", "NEUTRAL_B2"}};
    for (const auto& [r, b] : paare) {
        INFO(r << " / " << b);
        CHECK(wrap_deg(find_id(goals, r).at("anfahrt_deg").as_number() + 180.0) ==
              doctest::Approx(wrap_deg(find_id(goals, b).at("anfahrt_deg").as_number())));
    }
}

namespace {

// Alle Objekte einer Liste an gespiegelter Stelle wiederfinden (Punktsymmetrie), gleiche Variante.
void check_point_symmetric(const Json& list, const std::string& variante_key) {
    for (std::size_t i = 0; i < list.size(); ++i) {
        const double x = list[i].at("x_in").as_number();
        const double y = list[i].at("y_in").as_number();
        const int ebene = static_cast<int>(list[i].at("ebene").as_number());
        const std::string var = variante_key.empty() ? "" : list[i].at(variante_key).as_string();
        bool gefunden = false;
        for (std::size_t j = 0; j < list.size(); ++j) {
            if (std::fabs(list[j].at("x_in").as_number() + x) > 1e-6 ||
                std::fabs(list[j].at("y_in").as_number() + y) > 1e-6)
                continue;
            if (static_cast<int>(list[j].at("ebene").as_number()) != ebene)
                continue;
            if (!variante_key.empty() && list[j].at(variante_key).as_string() != var)
                continue;
            gefunden = true;
        }
        INFO(list[i].at("id").as_string());
        CHECK(gefunden);
    }
}

}  // namespace

TEST_CASE("field.json: Startobjekte - Cups (klar) und Pins (alle anderen, mit Variante)") {
    const Json f = field();
    const Json& cups = f.at("objekte_start").at("cups");
    const Json& pins = f.at("objekte_start").at("pins");
    const double half = f.at("feld_in").as_number() / 2.0;
    CHECK(cups.size() == 36);
    CHECK(pins.size() == 37);

    std::vector<std::string> ids;
    for (const Json* list : {&cups, &pins}) {
        for (std::size_t i = 0; i < list->size(); ++i) {
            const Json& o = (*list)[i];
            ids.push_back(o.at("id").as_string());
            INFO(ids.back());
            CHECK(std::fabs(o.at("x_in").as_number()) <= half);
            CHECK(std::fabs(o.at("y_in").as_number()) <= half);
        }
    }
    for (std::size_t i = 0; i < ids.size(); ++i)
        for (std::size_t j = i + 1; j < ids.size(); ++j)
            CHECK_MESSAGE(ids[i] != ids[j], "doppelte id: " << ids[i]);

    const std::vector<std::string> varianten = {"yellow", "red_yellow", "blue_yellow", "red_blue"};
    int rot_gelb = 0, blau_gelb = 0, gelb = 0, rot_blau = 0;
    for (std::size_t i = 0; i < pins.size(); ++i) {
        const std::string v = pins[i].at("variante").as_string();
        bool bekannt = false;
        for (const auto& k : varianten)
            bekannt = bekannt || k == v;
        INFO(pins[i].at("id").as_string());
        CHECK(bekannt);
        rot_gelb += v == "red_yellow";
        blau_gelb += v == "blue_yellow";
        gelb += v == "yellow";
        rot_blau += v == "red_blue";
        // Liegende Pins sagen, wohin die gelbe Seite zeigt; stehende nicht.
        if (pins[i].at("lage").as_string() == "liegt")
            CHECK_FALSE(pins[i].at("gelb_deg").is_null());
    }
    CHECK(rot_gelb == 8);
    CHECK(blau_gelb == 8);
    CHECK(gelb == 17);
    CHECK(rot_blau == 4);

    check_point_symmetric(cups, "");
    check_point_symmetric(pins, "");
}

TEST_CASE("field.json: Pins drehen sich mit der Feldmitte um 180 Grad (Farbe vertauscht, gelbe Seite gedreht)") {
    const Json f = field();
    const Json& pins = f.at("objekte_start").at("pins");
    auto tausch = [](const std::string& v) {
        return v == "red_yellow" ? std::string("blue_yellow") : v == "blue_yellow" ? std::string("red_yellow") : v;
    };
    for (std::size_t i = 0; i < pins.size(); ++i) {
        const Json& a = pins[i];
        bool gefunden = false;
        for (std::size_t j = 0; j < pins.size(); ++j) {
            const Json& b = pins[j];
            if (std::fabs(a.at("x_in").as_number() + b.at("x_in").as_number()) > 1e-6 ||
                std::fabs(a.at("y_in").as_number() + b.at("y_in").as_number()) > 1e-6 ||
                a.at("ebene").as_number() != b.at("ebene").as_number() ||
                b.at("variante").as_string() != tausch(a.at("variante").as_string()))
                continue;
            if (!a.at("gelb_deg").is_null() && wrap_deg(a.at("gelb_deg").as_number() + 180.0) !=
                                                   doctest::Approx(wrap_deg(b.at("gelb_deg").as_number())))
                continue;
            if (a.at("variante").as_string() == "red_blue") {
                const Json* oa = a.find("oben_farbe");
                const Json* ob = b.find("oben_farbe");
                if (!oa || !ob || oa->as_string() == ob->as_string())
                    continue;
            }
            gefunden = true;
        }
        INFO(a.at("id").as_string());
        CHECK(gefunden);
    }
}

namespace {

struct Start {
    double x, y, h;
};

Start start_of(const Json& f, const std::string& id) {
    const Json& p = find_id(f.at("posen"), id);
    REQUIRE_FALSE(p.at("x_in").is_null());
    REQUIRE_FALSE(p.at("y_in").is_null());
    REQUIRE_FALSE(p.at("h_deg").is_null());
    return {p.at("x_in").as_number(), p.at("y_in").as_number(), p.at("h_deg").as_number()};
}

// Dreieckiges Quadrant = Wand, zu der der Mittelpunkt gehört (Diagonalen trennen): 0 = +x, 1 = +y, 2 = -x, 3 = -y.
int wand_of(const Start& s) {
    if (std::fabs(s.x) >= std::fabs(s.y))
        return s.x > 0 ? 0 : 2;
    return s.y > 0 ? 1 : 3;
}

// Footprint beider Roboter: 15 in (Teamentscheidung 13. Dez 2026, SIM-55); die Regelgrenze SG2 bleibt 24 in. Pose steht mit dem Rücken an der Wand.
void check_start(const Json& f, const std::string& id, double seite_in) {
    INFO(id);
    const Start s = start_of(f, id);
    const double half = f.at("feld_in").as_number() / 2.0;
    const int wand = wand_of(s);
    const double abstand = wand % 2 == 0 ? half - std::fabs(s.x) : half - std::fabs(s.y);
    // Rückseite an der Wand: höchstens 1 in Luft (15-in-Roboter: Mitte 7,5 bis 8,5 in von der Wand).
    CHECK(abstand >= seite_in / 2.0 - 1e-9);
    CHECK(abstand <= seite_in / 2.0 + 1.0 + 1e-9);
    CHECK(std::fabs(s.x) + seite_in / 2.0 <= half + 1e-9);
    CHECK(std::fabs(s.y) + seite_in / 2.0 <= half + 1e-9);
    // Blick senkrecht von der Wand weg, ins Feld.
    const double ins_feld = wrap_deg(wand * 90.0 + 180.0);
    CHECK(wrap_deg(s.h) == doctest::Approx(ins_feld));
}

}  // namespace

TEST_CASE("field.json: Startposen an der Wand, ins Feld gerichtet, verschiedene Dreiecke (Quadrant Placement)") {
    const Json f = field();
    check_start(f, "START_ROBOT_A", 15.0);
    check_start(f, "START_ROBOT_B", 15.0);
    CHECK(wand_of(start_of(f, "START_ROBOT_A")) != wand_of(start_of(f, "START_ROBOT_B")));
}

TEST_CASE("field.json: keine Elementmitte liegt im Footprint der Startposen, die Roboter überlappen sich nicht") {
    const Json f = field();
    const double seite[2] = {15.0, 15.0};
    const char* ids[2] = {"START_ROBOT_A", "START_ROBOT_B"};
    Start s[2] = {start_of(f, ids[0]), start_of(f, ids[1])};
    auto innen = [&](int r, double x, double y) {
        return std::fabs(x - s[r].x) < seite[r] / 2.0 && std::fabs(y - s[r].y) < seite[r] / 2.0;
    };
    for (int r = 0; r < 2; ++r) {
        for (const char* key : {"goals", "toggles", "loader"}) {
            const Json& list = f.at(key);
            for (std::size_t i = 0; i < list.size(); ++i) {
                INFO(std::string(ids[r]) << " / " << list[i].at("id").as_string());
                CHECK_FALSE(innen(r, list[i].at("x_in").as_number(), list[i].at("y_in").as_number()));
            }
        }
        for (const char* key : {"cups", "pins"}) {
            const Json& list = f.at("objekte_start").at(key);
            for (std::size_t i = 0; i < list.size(); ++i) {
                INFO(std::string(ids[r]) << " / " << list[i].at("id").as_string());
                CHECK_FALSE(innen(r, list[i].at("x_in").as_number(), list[i].at("y_in").as_number()));
            }
        }
    }
    const double dx = std::fabs(s[0].x - s[1].x) - (seite[0] + seite[1]) / 2.0;
    const double dy = std::fabs(s[0].y - s[1].y) - (seite[0] + seite[1]) / 2.0;
    CHECK((dx >= 0.0 || dy >= 0.0));
}

// SIM-55: Beide Roboter sind 15 in groß. Der Footprint der Startposen hält Abstand zu Toggles, Loadern und Goal-Mitten (der Preload wird vorn gehalten und darf
// nichts berühren, SG5 v2.2); 3 in ist eine Schätzgrenze, die echte Lage von Greifer und Preload misst der Mensch.
TEST_CASE("field.json: Startposen halten mindestens 3 in Abstand zu Toggles, Loadern und Goals") {
    const Json f = field();
    const double h = 15.0 / 2.0;
    for (const char* id : {"START_ROBOT_A", "START_ROBOT_B"}) {
        const Start s = start_of(f, id);
        for (const char* key : {"goals", "toggles", "loader"}) {
            const Json& list = f.at(key);
            for (std::size_t i = 0; i < list.size(); ++i) {
                INFO(std::string(id) << " / " << list[i].at("id").as_string());
                const double dx = std::max(0.0, std::fabs(list[i].at("x_in").as_number() - s.x) - h);
                const double dy = std::max(0.0, std::fabs(list[i].at("y_in").as_number() - s.y) - h);
                CHECK(std::sqrt(dx * dx + dy * dy) >= 3.0);
            }
        }
    }
}

// SIM-54, Game Manual v2.1 S. 107/108: Die Bandmitte der Raute liegt auf den Kachel-Kreuzungen (23,54 in von der Feldmitte). Gewertet wird die
// Fläche innerhalb der **Innenkanten** des 2,5 in breiten Bands (SC6, Glossar „Midfield“). Die Bemaßung 34,05 in passt nicht genau dazu; bis zur Messung am Feld
// gilt der kleinste Wert (Mensch, 2026-12-08). seite_in ist die Kante dieser Wertungsfläche.
TEST_CASE("field.json: Midfield-Kante folgt aus den Kachel-Kreuzungen minus Bandbreite") {
    const Json f = field();
    const Json& m = f.at("midfield");
    REQUIRE(m.find("kante_bandmitte_in") != nullptr);
    REQUIRE(m.find("band_in") != nullptr);
    REQUIRE(m.find("quelle") != nullptr);
    CHECK(m.at("kante_bandmitte_in").as_number() == doctest::Approx(23.54 * std::sqrt(2.0)).epsilon(0.001));
    CHECK(m.at("band_in").as_number() == doctest::Approx(2.5));
    CHECK(m.at("seite_in").as_number() ==
          doctest::Approx(m.at("kante_bandmitte_in").as_number() - m.at("band_in").as_number()));
}

// MIDFIELD_S/MIDFIELD_R: Parkposen für Matchende (SC6: zumindest teilweise im Midfield) und Bedienposen für das Midfield-Goal.
// Richtung frei (Mensch, A-09): Roboter A von Westen, Roboter B von Süden, die Wege kreuzen sich nicht. Midfield: Quadrat (Wertungsfläche, Kante seite_in), um 45 Grad gedreht, also |x| + |y| <= seite / sqrt(2).
TEST_CASE(
    "field.json: Midfield-Parkposen - im Feld, teilweise im Midfield, Goal-Mitte frei, Roboter überlappen sich nicht") {
    const Json f = field();
    const double half = f.at("feld_in").as_number() / 2.0;
    const double raute = f.at("midfield").at("seite_in").as_number() / std::sqrt(2.0);
    const double seite[2] = {15.0, 15.0};
    const char* ids[2] = {"MIDFIELD_S", "MIDFIELD_R"};
    Start s[2] = {start_of(f, ids[0]), start_of(f, ids[1])};
    for (int r = 0; r < 2; ++r) {
        INFO(ids[r]);
        const double h = seite[r] / 2.0;
        CHECK(std::fabs(s[r].x) + h <= half + 1e-9);
        CHECK(std::fabs(s[r].y) + h <= half + 1e-9);
        // Die dem Mittelpunkt nächste Ecke liegt im Midfield.
        const double cx = std::fabs(s[r].x) - h > 0 ? std::fabs(s[r].x) - h : 0.0;
        const double cy = std::fabs(s[r].y) - h > 0 ? std::fabs(s[r].y) - h : 0.0;
        CHECK(cx + cy < raute);
        // Die Goal-Mitte (0/0) liegt nicht im Footprint.
        const bool mitte_im_footprint = std::fabs(s[r].x) < h && std::fabs(s[r].y) < h;
        CHECK_FALSE(mitte_im_footprint);
    }
    const double dx = std::fabs(s[0].x - s[1].x) - (seite[0] + seite[1]) / 2.0;
    const double dy = std::fabs(s[0].y - s[1].y) - (seite[0] + seite[1]) / 2.0;
    CHECK((dx >= 0.0 || dy >= 0.0));
}

// A-09: Von beiden Posen aus zeigt der Roboter auf das Midfield-Goal. Der Abstand Vorderkante bis Goal-Mitte ist plausibel (Goal-Grundfläche 5,6 in). Die echte Reichweite von Lift/Claw ist TODO(HW) (M-11) und wird hier nicht vorausgesetzt.
TEST_CASE("field.json: Midfield-Posen zeigen auf das Goal, Vorderkante in plausiblem Abstand") {
    const Json f = field();
    const Json& g = find_id(f.at("goals"), "MIDFIELD");
    const double gx = g.at("x_in").as_number(), gy = g.at("y_in").as_number();
    const double seite[2] = {15.0, 15.0};
    const char* ids[2] = {"MIDFIELD_S", "MIDFIELD_R"};
    for (int r = 0; r < 2; ++r) {
        INFO(ids[r]);
        const Json& p = find_id(f.at("posen"), ids[r]);
        const double x = p.at("x_in").as_number(), y = p.at("y_in").as_number(), h = p.at("h_deg").as_number();
        const double rad = h * 3.14159265358979323846 / 180.0;
        const double ax = std::cos(rad), ay = std::sin(rad);
        const double dx = gx - x, dy = gy - y;
        const double laengs = dx * ax + dy * ay;
        const double quer = -dx * ay + dy * ax;
        CHECK(std::fabs(quer) < 0.5);
        const double vorn = laengs - seite[r] / 2.0;
        CHECK(vorn >= 8.0);
        CHECK(vorn <= 24.0);
    }
}

// SIM-46: Der Toggle sitzt an der Wand, der Roboter kann nicht auf ihn fahren. Zu jedem Toggle gibt es eine Anfahrpose
// APPROACH_<TOGGLE> senkrecht vor der Wand: der 15″-Roboter B (Umriss CAD-01) passt mit Abstand an die Wand (Innenmaß
// Portable 140,4″, SIM-33) und der Toggle ist nah genug (Schätzgrenze; die echte Reichweite misst M-11).
TEST_CASE("field.json: jeder Toggle hat eine Anfahrpose vor der Wand") {
    const Json f = field();
    const double inner_half_in = 70.2;
    const double robot_b_half_length_in = 14.88 / 2.0;
    const double wall_gap_min_in = 1.0;
    const double reach_max_in = 11.0;
    const Json& toggles = f.at("toggles");
    REQUIRE(toggles.size() == 4);
    for (std::size_t i = 0; i < toggles.size(); ++i) {
        const std::string id = toggles[i].at("id").as_string();
        INFO(id);
        const Json& pose = find_id(f.at("posen"), "APPROACH_" + id);
        const double tx = toggles[i].at("x_in").as_number(), ty = toggles[i].at("y_in").as_number();
        const double px = pose.at("x_in").as_number(), py = pose.at("y_in").as_number();
        const bool on_x_wall = std::fabs(tx) > std::fabs(ty);
        CHECK((on_x_wall ? py : px) == doctest::Approx(on_x_wall ? ty : tx));  // senkrecht vor dem Toggle
        const double wall_in = on_x_wall ? std::fabs(px) : std::fabs(py);
        CHECK(wall_in + robot_b_half_length_in + wall_gap_min_in <= inner_half_in);
        CHECK(std::hypot(px - tx, py - ty) <= reach_max_in);
        CHECK(wrap_deg(pose.at("h_deg").as_number()) ==
              doctest::Approx(wrap_deg(toggles[i].at("wand_deg").as_number())));
    }
}
