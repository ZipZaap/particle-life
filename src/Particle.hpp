#pragma once

#include <SFML/System/Vector2.hpp>

// A single particle. This is a "plain data" struct: it just holds values and
// has no behaviour of its own. The physics that moves it lives in Simulation.
//
// `sf::Vector2f` is SFML's 2D vector of floats. It supports +, -, and
// multiplication by a scalar, which makes the physics code read naturally.
struct Particle
{
    sf::Vector2f position;            // where the particle is, in pixels
    sf::Vector2f velocity{0.f, 0.f};  // how fast it is moving, in pixels/second
    int type = 0;                     // which "species" it is (an index into Config::colors)
};
