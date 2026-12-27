#include "core/document/printers.h"

namespace mulciber {

const std::vector<NamedBed>& CommonBeds() {
  // Where the cutter of these printers is.
  static const Bed cutter_in_corner{256, 256, 250, false, {{{0, 0, 0}, {18, 28, 0}}}};
  static const std::vector<NamedBed> beds = {
      {"Bambu Lab A1, P2S", {256, 256, 256}},
      {"Bambu Lab A1 mini, Prusa MINI", {180, 180, 180}},
      {"Bambu Lab P1P, P1S, X1, X1 Carbon, X1E", cutter_in_corner},
      {"Bambu Lab H2C", {330, 320, 325}},
      {"Bambu Lab H2D", {350, 320, 325}},
      {"Bambu Lab H2S", {340, 320, 340}},
      {"Anker M5", {235, 235, 250}},
      {"Anycubic Kobra Max", {400, 400, 450}},
      {"Anycubic Kobra Plus", {300, 300, 350}},
      {"Creality Ender-3, K1; Anycubic Kobra 2; Anker M5C", {220, 220, 250}},
      {"Creality Ender-3 S1", {220, 220, 270}},
      {"Creality Ender-3 V3 Plus", {300, 300, 330}},
      {"Creality Ender-5", {220, 220, 300}},
      {"Creality K1 Max", {300, 300, 300}},
      {"Creality CR-10", {300, 300, 400}},
      {"Elegoo Neptune 4", {225, 225, 265}},
      {"Elegoo Neptune 4 Plus", {320, 320, 385}},
      {"Elegoo Neptune 4 Max", {420, 420, 480}},
      {"Prusa MK3S", {250, 210, 210}},
      {"Qidi Q1 Pro", {245, 245, 240}},
      {"Qidi X-Plus 4", {305, 305, 280}},
      {"Qidi X-Max 3", {325, 325, 315}},
      {"Voron 0.1", {120, 120, 120}},
      {"Voron 2.4 250", {250, 250, 225}},
      {"Voron 2.4 300", {300, 300, 275}},
      {"Voron 2.4 350", {350, 350, 325}},
  };
  return beds;
}

}  // namespace mulciber
