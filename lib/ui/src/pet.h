#pragma once
#include <string>

#include "canvas.h"
#include "model.h"

namespace ui {
// Medidas do bichinho em unidades de `u` pixels, sem os adereços que ficam em cima dele.
constexpr int kPetW = 18, kPetH = 10;
// Um desenho original por IA.
enum class Species : uint8_t { Bunny, Robot, Chick, Cat, Alien, Jelly };
Species speciesOf(const std::string &agent);
// (cx, floor) é o meio dos pés. `t` em ms; `seed` tira os bichinhos do compasso.
void drawPet(Canvas &c, int cx, int floor, int u, core::Mood mood, uint32_t color, uint32_t t, uint32_t seed,
             Species kind = Species::Bunny);
}  // namespace ui
